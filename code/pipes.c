/*
 * pipes.c : pipes, arrière-plan et signaux (jalon 3).
 *
 *   - cmd1 -> cmd2 -> ... : un fork() par commande ; un tube (pipe) relie la sortie
 *     de la commande i à l'entrée de la commande i+1 grâce à dup2(). Le tube est un
 *     moyen de communication entre processus (IPC).
 *   - cmd & : on n'attend pas la fin ; le job est enregistré et affiché "[1] PID".
 *   - SIGCHLD : le shell récolte (waitpid) les fils d'arrière-plan terminés, donc
 *     aucun zombie (processus terminé mais pas encore attendu par son père).
 *   - SIGINT : Ctrl+C tue la commande au premier plan, mais pas le shell.
 */
#include "shell.h"

// Nombre maximal de jobs d'arrière-plan suivis en même temps.
#define MAXJ 64

// Un job = une ligne lancée en arrière-plan (une commande ou un pipeline).
// active : case utilisée ; finished : tous les processus sont terminés ;
// remaining : nombre de processus encore vivants.
typedef struct {
    volatile sig_atomic_t active, finished, remaining;
    pid_t pids[MAXC];
    int count;
    char cmd[256];
} Job;

static Job jobs[MAXJ];

/*
 * Gestionnaire de SIGCHLD : récolte avec waitpid(WNOHANG) les processus de jobs
 * d'arrière-plan qui viennent de se terminer, ce qui évite les zombies. On n'utilise
 * que des fonctions sûres dans un gestionnaire de signal (pas de printf) ;
 * l'affichage de "Done" se fait plus tard, dans notify_done().
 */
static void on_sigchld(int sig) {
    (void)sig;
    int saved = errno, status;
    for (int j = 0; j < MAXJ; j++) {
        if (!jobs[j].active || jobs[j].finished) continue;
        for (int k = 0; k < jobs[j].count; k++) {
            pid_t pid = jobs[j].pids[k];
            if (pid <= 0) continue;
            pid_t r = waitpid(pid, &status, WNOHANG);
            if (r == pid || (r == -1 && errno == ECHILD)) {
                jobs[j].pids[k] = 0;
                jobs[j].remaining--;
            }
        }
        if (jobs[j].remaining <= 0) jobs[j].finished = 1;
    }
    errno = saved;
}

// Bloque SIGCHLD pour éviter une course critique : un fils très rapide ne doit pas
// être récolté avant d'avoir été enregistré dans la table des jobs.
static void block_chld(sigset_t *old) {
    sigset_t b;
    sigemptyset(&b);
    sigaddset(&b, SIGCHLD);
    sigprocmask(SIG_BLOCK, &b, old);
}

// Enregistre un job dans la première case libre et retourne son numéro (1, 2, ...).
static int job_add(const pid_t *pids, int n, const char *cmd) {
    sigset_t old;
    block_chld(&old);
    int slot = -1;
    for (int j = 0; j < MAXJ && slot < 0; j++)
        if (!jobs[j].active) slot = j;
    if (slot >= 0) {
        for (int k = 0; k < n; k++) jobs[slot].pids[k] = pids[k];
        jobs[slot].count = n;
        jobs[slot].remaining = n;
        jobs[slot].finished = 0;
        snprintf(jobs[slot].cmd, sizeof jobs[slot].cmd, "%s", cmd);
        jobs[slot].active = 1;
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    return slot + 1;
}

// Affiche "[n]+  Done  commande" pour chaque job terminé, puis libère sa case.
void notify_done(void) {
    sigset_t old;
    block_chld(&old);
    for (int j = 0; j < MAXJ; j++)
        if (jobs[j].active && jobs[j].finished) {
            printf("[%d]+  Done                    %s\n", j + 1, jobs[j].cmd);
            jobs[j].active = 0;
        }
    fflush(stdout);
    sigprocmask(SIG_SETMASK, &old, NULL);
}

/*
 * Attend les processus d'un pipeline lancé au premier plan.
 * Retourne le code de retour de la DERNIÈRE commande (comme le shell Bash) :
 * le code de sortie, ou 128 + numéro du signal si elle a été tuée (130 pour Ctrl+C).
 */
static int wait_fg(pid_t *pids, int n) {
    int last = 0;
    for (int i = 0; i < n; i++) {
        int st;
        pid_t r;
        while ((r = waitpid(pids[i], &st, 0)) == -1 && errno == EINTR);
        if (r == -1) {
            last = 1;
            continue;
        }
        if (i == n - 1) {
            if (WIFEXITED(st))
                last = WEXITSTATUS(st);
            else if (WIFSIGNALED(st)) {
                last = 128 + WTERMSIG(st);
                if (WTERMSIG(st) == SIGINT) printf("\n");
            }
        }
    }
    return last;
}

/*
 * Lance les nc commandes du pipeline.
 *   bg = 1 : exécution en arrière-plan (ligne terminée par &) ;
 *   label : texte de la commande, affiché dans le message Done.
 * prev est l'extrémité de lecture du tube précédent (-1 pour la première commande).
 */
int run_pipeline(char **cmds, int nc, int bg, const char *label) {
    sigset_t old;
    // SIGCHLD est bloqué pendant la création des fils (voir block_chld).
    block_chld(&old);
    pid_t pids[MAXC];
    int prev = -1, fd[2], started = 0, ok = 1;
    for (int i = 0; i < nc && ok; i++) {
        char *args[MAXA];
        int q[MAXA];
        if (!tokenize(cmds[i], args, q)) {
            fprintf(stderr, "ocsh: empty command in pipeline\n");
            break;
        }
        // Sauf pour la dernière commande, on crée un tube vers la suivante :
        // fd[0] = lecture, fd[1] = écriture.
        if (i < nc - 1 && pipe(fd) < 0) {
            perror("ocsh: pipe");
            break;
        }
        // Un processus fils par commande.
        pid_t pid = fork();
        if (pid < 0) {
            perror("ocsh: fork");
            if (i < nc - 1) {
                close(fd[0]);
                close(fd[1]);
            }
            break;
        }
        // === Processus FILS ===
        if (pid == 0) {
            sigprocmask(SIG_SETMASK, &old, NULL);
            // Le shell ignore SIGINT, et "ignoré" est conservé après exec : au premier plan on
            // remet le comportement par défaut pour que Ctrl+C tue la commande ; en arrière-plan
            // on le laisse ignoré pour qu'un Ctrl+C ne tue pas les jobs.
            signal(SIGINT, bg ? SIG_IGN : SIG_DFL);
            // Un job d'arrière-plan ne doit pas lire le clavier : son entrée est /dev/null.
            if (bg && prev < 0) {
                int z = open("/dev/null", O_RDONLY);
                if (z >= 0) {
                    dup2(z, STDIN_FILENO);
                    close(z);
                }
            }
            // Pas la première commande : son entrée standard vient du tube précédent.
            if (prev >= 0) {
                dup2(prev, STDIN_FILENO);
                close(prev);
            }
            // Pas la dernière commande : sa sortie standard va dans le tube vers la suivante.
            // On ferme les extrémités inutiles : sans cela la commande suivante ne recevrait
            // jamais la fin de fichier et resterait bloquée.
            if (i < nc - 1) {
                close(fd[0]);
                dup2(fd[1], STDOUT_FILENO);
                close(fd[1]);
            }
            // Redirections > >> < de cette commande (elles priment sur le tube).
            if (redirect(args, q) < 0) _exit(1);
            if (!args[0]) _exit(0);
            // Builtin d'affichage (say, path, ...) : exécuté dans le fils, donc utilisable dans un
            // pipeline. Sinon (-1), on lance un programme externe.
            int st = run_builtin(args);
            if (st >= 0) {
                fflush(stdout);
                _exit(st);
            }
            // execvp remplace le programme du fils par la commande (cherchée dans PATH) ;
            // il ne revient que si la commande est introuvable.
            execvp(args[0], args);
            fprintf(stderr, "ocsh: %s: %s\n", args[0], strerror(errno));
            // 127 = commande introuvable, comme dans Bash. _exit (et non exit) car on ne doit pas
            // vider les tampons d'affichage hérités du père.
            _exit(127);
        }
        // === Processus PÈRE (le shell) : il ferme ses copies des extrémités de tube ===
        pids[started++] = pid;
        if (prev >= 0) close(prev);
        prev = -1;
        if (i < nc - 1) {
            close(fd[1]);
            prev = fd[0];
        }
        ok = 1;
        if (i == nc - 1) ok = 2;
    }
    if (prev >= 0) close(prev);
    // Erreur de création (fork, pipe, commande vide) : on arrête les fils déjà lancés.
    if (ok != 2) {
        for (int i = 0; i < started; i++) {
            kill(pids[i], SIGTERM);
            waitpid(pids[i], NULL, 0);
        }
        sigprocmask(SIG_SETMASK, &old, NULL);
        return 1;
    }
    // Arrière-plan : on enregistre le job, on affiche "[numéro] PID" et on rend la main.
    if (bg) {
        int id = job_add(pids, started, label);
        sigprocmask(SIG_SETMASK, &old, NULL);
        last_bg = pids[started - 1];
        printf("[%d] %d\n", id, (int)last_bg);
        fflush(stdout);
        return 0;
    }
    sigprocmask(SIG_SETMASK, &old, NULL);
    // Premier plan : on attend la fin de toutes les commandes.
    return wait_fg(pids, started);
}

/*
 * Installe les gestionnaires de signaux du shell : SIGCHLD récolte les jobs terminés
 * (SA_RESTART relance les appels système interrompus, SA_NOCLDSTOP ignore les
 * arrêts) et SIGINT est ignoré pour que Ctrl+C ne tue pas le shell.
 */
void setup_signals(void) {
    struct sigaction sa = {0};
    sa.sa_handler = on_sigchld;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, NULL);
    signal(SIGINT, SIG_IGN);
}
