/*
 * extras.c : fonctions du jalon 5.
 *
 *   - substitution de commande $(...) et `...` (capture)
 *   - complétion des commandes avec Tab (readline)
 *   - lecture du fichier de configuration ~/.ocshrc (load_rc)
 * L'historique des commandes est géré par readline (add_history dans main.c).
 */
#include "shell.h"

// Noms proposés par la touche Tab en début de ligne.
static const char *names[] = {"go",     "path",    "say",  "list", "show", "copy",   "move",   "del",
                              "newdir", "newfile", "past", "info", "quit", "osinfo", "export", NULL};

/*
 * Exécute cmd dans un processus fils dont la sortie est branchée sur un tube, puis
 * lit ce tube. C'est la substitution $(cmd) : le texte obtenu (sans les retours à
 * la ligne finaux) remplace l'expression dans la ligne d'origine.
 * Le résultat est alloué avec calloc : l'appelant doit le libérer avec free.
 */
char *capture(const char *cmd) {
    int fd[2];
    char *buf = calloc(MAXL, 1);
    if (pipe(fd) < 0) return buf;
    pid_t pid = fork();
    // Fils : sa sortie standard va dans le tube, puis il exécute la commande.
    if (pid == 0) {
        close(fd[0]);
        dup2(fd[1], STDOUT_FILENO);
        close(fd[1]);
        signal(SIGINT, SIG_DFL);
        int c = execute_line(cmd);
        fflush(stdout);
        _exit(c);
    }
    close(fd[1]);
    size_t n = 0;
    ssize_t r;
    // Père : lit tout ce que le fils écrit, jusqu'à la fin du tube.
    while (pid > 0 && n < MAXL - 1 && (r = read(fd[0], buf + n, MAXL - 1 - n)) > 0) n += (size_t)r;
    close(fd[0]);
    // On attend le fils : sinon il resterait zombie.
    if (pid > 0) waitpid(pid, NULL, 0);
    while (n > 0 && buf[n - 1] == '\n') n--;
    buf[n] = '\0';
    return buf;
}

// Générateur de readline : renvoie à chaque appel le nom suivant qui commence par t.
static char *gen(const char *t, int state) {
    static int i;
    static size_t len;
    if (!state) {
        i = 0;
        len = strlen(t);
    }
    while (names[i]) {
        const char *n = names[i++];
        if (!strncmp(n, t, len)) return strdup(n);
    }
    return NULL;
}

// Complétion des commandes seulement pour le premier mot ; ailleurs readline complète
// les noms de fichiers (comportement par défaut).
static char **complete(const char *t, int start, int end) {
    (void)end;
    return start == 0 ? rl_completion_matches(t, gen) : NULL;
}

// Installe la fonction de complétion de readline.
void setup_completion(void) {
    rl_attempted_completion_function = complete;
}

/*
 * Exécute ligne par ligne le fichier ~/.ocshrc (lignes vides et # ignorées).
 * Permet de définir des variables ou des commandes de démarrage.
 */
void load_rc(void) {
    const char *home = getenv("HOME");
    char path[512], line[MAXL];
    if (!home) return;
    snprintf(path, sizeof path, "%s/.ocshrc", home);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = '\0';
        if (line[0] && line[0] != '#') execute_line(line);
    }
    fclose(f);
}
