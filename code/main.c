/*
 * main.c : boucle principale du shell (jalon 1).
 *
 * Le shell répète : afficher le prompt, lire une ligne (readline), la découper
 * selon l'opérateur ->, puis créer un processus par commande avec fork(), le
 * transformer avec execvp() et attendre sa fin avec waitpid().
 *
 * Ce fichier contient aussi l'analyse d'une ligne : découpage en mots
 * (tokenize) et découpage en commandes reliées par des pipes (split_pipeline).
 */
#include "shell.h"

// Code de retour de la dernière commande ($?) et drapeau de la boucle principale.
int last_status = 0, running = 1;

// PID du dernier job lancé avec & ($!).
pid_t last_bg = 0;

/*
 * Découpe une commande en mots (le tableau argv attendu par execvp).
 *
 * Les guillemets "..." et '...' regroupent plusieurs mots en un seul et sont
 * retirés ; l'antislash protège le caractère suivant. Le travail se fait EN PLACE :
 * r lit la chaîne, w écrit le mot nettoyé (w <= r), donc aucune allocation.
 * quoted[i] vaut 1 si le mot i contenait des guillemets : un ">" entre
 * guillemets n'est alors pas une redirection.
 * Retourne le nombre de mots ; args est terminé par NULL.
 */
int tokenize(char *s, char **args, int *quoted) {
    int n = 0;
    char *r = s, *w = s;
    while (*r) {
        while (isspace((unsigned char)*r)) r++;
        if (!*r || n >= MAXA - 1) break;
        // Début d'un nouveau mot.
        args[n] = w;
        int qd = 0;
        char q = 0;
        while (*r && (q || !isspace((unsigned char)*r))) {
            // Dans des guillemets : tout est copié tel quel, sauf le guillemet fermant.
            if (q) {
                if (*r == q) {
                    q = 0;
                    r++;
                } else if (q == '"' && *r == '\\' && (r[1] == '"' || r[1] == '\\')) {
                    r++;
                    *w++ = *r++;
                } else
                    *w++ = *r++;
            // Ouverture d'un guillemet : on mémorise son type et on note que le mot est "quoté".
            } else if (*r == '\'' || *r == '"') {
                q = *r++;
                qd = 1;
            } else if (*r == '\\' && r[1]) {
                r++;
                *w++ = *r++;
                qd = 1;
            } else
                *w++ = *r++;
        }
        // On saute l'espace qui termine le mot avant d'y écrire le '\0' de fin.
        int more = *r != '\0';
        if (more) r++;
        *w++ = '\0';
        quoted[n++] = qd;
    }
    args[n] = NULL;
    return n;
}

/*
 * Découpe la ligne aux opérateurs -> situés hors guillemets.
 *
 * "show f.txt -> wc -l" donne deux commandes : "show f.txt" et "wc -l".
 * Chaque -> est remplacé par '\0' et cmds[i] pointe sur chaque morceau.
 * Retourne le nombre de commandes, ou -1 en cas d'erreur (guillemet non fermé,
 * commande vide comme "ls ->", trop de commandes).
 */
int split_pipeline(char *s, char **cmds) {
    int n = 0;
    char q = 0;
    cmds[n++] = s;
    for (char *p = s; *p; p++) {
        if (q) {
            if (*p == q) q = 0;
        } else if (*p == '\'' || *p == '"')
            q = *p;
        else if (*p == '\\' && p[1])
            p++;
        // Opérateur -> hors guillemets : on coupe ici, la commande suivante commence après.
        else if (p[0] == '-' && p[1] == '>') {
            if (n >= MAXC) return -1;
            *p = '\0';
            cmds[n++] = p + 2;
            p++;
        }
    }
    // Un guillemet resté ouvert est une erreur de syntaxe.
    if (q) return -1;
    for (int i = 0; i < n; i++) {
        while (isspace((unsigned char)*cmds[i])) cmds[i]++;
        size_t len = strlen(cmds[i]);
        while (len && isspace((unsigned char)cmds[i][len - 1])) cmds[i][--len] = '\0';
        // Une commande vide (par exemple "ls ->") est refusée.
        if (len == 0) return -1;
    }
    return n;
}

/*
 * Exécute une ligne complète (utilisée par la boucle interactive, le mode script,
 * les substitutions $(...) et le fichier .ocshrc). Les étapes :
 *   1. développer $(...), `...`, $((...)) et les variables ;
 *   2. repérer un '&' final (exécution en arrière-plan) ;
 *   3. découper la ligne selon -> ;
 *   4. une commande seule qui modifie le shell (go, export, quit, NOM=valeur) est
 *      exécutée par le shell lui-même ;
 *   5. sinon on lance le pipeline : un processus par commande.
 * Retourne le code de retour, aussi mémorisé dans last_status.
 */
int execute_line(const char *line) {
    char exp[MAXL], label[256], copy[MAXL];
    // Étape 1 : substitutions et variables (variables.c).
    expand(line, exp);
    size_t n = strlen(exp);
    while (n && isspace((unsigned char)exp[n - 1])) exp[--n] = '\0';
    int bg = 0;
    // Étape 2 : un & en fin de ligne demande l'exécution en arrière-plan.
    if (n && exp[n - 1] == '&') {
        bg = 1;
        exp[--n] = '\0';
        while (n && isspace((unsigned char)exp[n - 1])) exp[--n] = '\0';
    }
    char *s = exp;
    while (isspace((unsigned char)*s)) s++;
    if (!*s || *s == '#') return last_status;
    // Texte de la commande, gardé pour le message "Done" des jobs.
    snprintf(label, sizeof label, "%.255s", s);
    char *cmds[MAXC];
    // Étape 3 : découpage selon l'opérateur ->.
    int nc = split_pipeline(s, cmds);
    if (nc < 0) {
        fprintf(stderr, "ocsh: invalid command or empty pipeline\n");
        return last_status = 2;
    }
    // Étape 4 : go, export, quit et les affectations doivent s'exécuter dans le shell
    // lui-même : un processus fils ne peut pas changer le dossier courant ni les
    // variables de son père (c'est pourquoi go/cd est un builtin et non un programme).
    if (nc == 1 && !bg) {
        char *args[MAXA];
        int q[MAXA];
        snprintf(copy, sizeof copy, "%s", cmds[0]);
        if (tokenize(copy, args, q) && is_state_builtin(args)) return last_status = state_builtin(args);
    }
    // Étape 5 : toutes les autres commandes passent par un fork() dans pipes.c.
    return last_status = run_pipeline(cmds, nc, bg, label);
}

/*
 * Point d'entrée. Sans argument : mode interactif (boucle REPL).
 * Avec un argument : mode script, par exemple ./ocsh script.ocsh (jalon 6).
 */
int main(int argc, char **argv) {
    // Installe SIGCHLD (récolte des jobs) et ignore SIGINT dans le shell.
    setup_signals();
    if (argc > 1) return run_script(argv[1]);
    // Complétion des noms de commandes avec la touche Tab.
    setup_completion();
    // Exécute le fichier de configuration ~/.ocshrc s'il existe.
    load_rc();
    while (running) {
        // Avant chaque prompt, affiche les jobs d'arrière-plan terminés ("Done").
        notify_done();
        // Lecture d'une ligne avec édition et historique (bibliothèque readline).
        char *c = readline("ocsh> ");
        // Ctrl+D (fin de fichier) : on quitte le shell.
        if (!c) {
            printf("\n");
            break;
        }
        if (*c) {
            // Mémorise la ligne pour les flèches haut/bas et pour la commande past.
            add_history(c);
            execute_line(c);
        }
        free(c);
    }
    return last_status;
}
