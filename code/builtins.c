/*
 * builtins.c : commandes internes et alias (jalon 2).
 *
 * Builtins : go (cd), quit (exit), path (pwd), say (echo), info (help),
 * past (history), osinfo, export. Alias : list, show, copy, move, del, newdir,
 * newfile, traduits vers ls, cat, cp, mv, rm, mkdir, touch.
 */
#include "shell.h"

// Table des alias : nom OCSH -> commande système réellement exécutée par execvp.
static const char *aliases[][2] = {{"list", "ls"}, {"show", "cat"},     {"copy", "cp"},      {"move", "mv"},
                                   {"del", "rm"},  {"newdir", "mkdir"}, {"newfile", "touch"}};

/*
 * Vrai pour les commandes qui doivent modifier le shell lui-même : go (dossier
 * courant), export / NOM=valeur (variables d'environnement) et quit.
 * Un processus fils ne peut pas modifier son père : exécutées dans un fils, ces
 * commandes n'auraient aucun effet. C'est pourquoi elles sont des builtins.
 */
int is_state_builtin(char **a) {
    return !strcmp(a[0], "go") || !strcmp(a[0], "export") || !strcmp(a[0], "quit") ||
           (valid_assign(a[0]) && !a[1]);
}

/*
 * Exécute go, export, NOM=valeur ou quit dans le processus du shell.
 * Retourne le code de retour (0 si tout va bien).
 */
int state_builtin(char **a) {
    if (!strcmp(a[0], "quit")) {
        printf("Goodbye!\n");
        running = 0;
        return last_status;
    }
    // go sans argument (ou ~) : dossier personnel ; sinon chdir() vers le dossier demandé.
    if (!strcmp(a[0], "go")) {
        const char *d = (!a[1] || !strcmp(a[1], "~")) ? getenv("HOME") : a[1];
        if (!d || chdir(d) != 0) {
            perror("go");
            return 1;
        }
        return 0;
    }
    const char *kv = !strcmp(a[0], "export") ? a[1] : a[0];
    if (!kv || !valid_assign(kv)) {
        printf("Usage: export NOM=valeur\n");
        return 1;
    }
    char *copy = strdup(kv), *eq = strchr(copy, '=');
    *eq = '\0';
    int r = setenv(copy, eq + 1, 1) != 0;
    free(copy);
    return r;
}

/*
 * Exécute un builtin d'affichage dans le processus courant (un fils du pipeline).
 * Retourne son code de retour, ou -1 si a[0] n'est pas un builtin : l'appelant
 * lance alors le programme externe avec execvp().
 */
int run_builtin(char **a) {
    for (size_t i = 0; i < sizeof aliases / sizeof aliases[0]; i++)
        if (!strcmp(a[0], aliases[i][0])) a[0] = (char *)aliases[i][1];
    if (is_state_builtin(a)) return state_builtin(a);
    // path : affiche le dossier courant (getcwd).
    if (!strcmp(a[0], "path")) {
        char cwd[1024];
        if (!getcwd(cwd, sizeof cwd)) {
            perror("path");
            return 1;
        }
        printf("%s\n", cwd);
        return 0;
    }
    // say : affiche ses arguments séparés par un espace.
    if (!strcmp(a[0], "say")) {
        for (int i = 1; a[i]; i++) printf("%s%s", a[i], a[i + 1] ? " " : "");
        printf("\n");
        return 0;
    }
    // osinfo : message demandé par l'énoncé.
    if (!strcmp(a[0], "osinfo")) {
        printf("Systèmes d’Exploitation -- UIR/ESIN\n");
        return 0;
    }
    // past : affiche l'historique gardé par readline.
    if (!strcmp(a[0], "past")) {
        HIST_ENTRY **h = history_list();
        for (int i = 0; h && h[i]; i++) printf("%4d  %s\n", i + 1, h[i]->line);
        return 0;
    }
    if (!strcmp(a[0], "info")) {
        printf("OCSH - Commandes disponibles\n");
        printf("  go [dir] path say list show copy move del newdir newfile\n");
        printf("  past osinfo info quit export NOM=valeur\n");
        printf("  cmd1 -> cmd2 : pipe ; > >> < : redirections ; & : arriere-plan\n");
        return 0;
    }
    return -1;
}
