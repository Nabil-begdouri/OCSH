/*
 * script.c : mode script (jalon 6), lancé par ./ocsh script.ocsh.
 *
 * Le fichier est lu en mémoire (une ligne = une instruction) puis interprété :
 *   if cmd / then / else / fi          cmd vraie si son code de retour vaut 0
 *   for x in a b c / do / done         x prend chaque valeur de la liste
 *   while cmd / do / done              répète tant que cmd est vraie
 *   break, continue                    dans une boucle
 * Les structures peuvent être imbriquées. Une erreur de syntaxe affiche
 * "ocsh: line N: ..." et termine le script avec le code 2.
 */
#include "shell.h"

// loop_depth : nombre de boucles ouvertes (pour détecter un break hors boucle) ;
// loop_flag : 1 = break demandé, 2 = continue demandé ;
// fatal : 1 après une erreur de syntaxe, pour arrêter l'interprétation.
static int loop_depth = 0, loop_flag = 0, fatal = 0;

// Lignes du script (sans lignes vides ni commentaires) et leur numéro dans le fichier.
static char **L = NULL;

static int *LN = NULL, NL = 0;

// Copie le premier mot d'une ligne (mot-clé if, for, while, fi, done...).
static void word0(const char *s, char *out) {
    size_t k = 0;
    while (isspace((unsigned char)*s)) s++;
    while (*s && !isspace((unsigned char)*s) && *s != ';' && k < 63) out[k++] = *s++;
    out[k] = '\0';
}

// Mots qui ouvrent un bloc, fermés par fi (if) ou done (for, while).
static int is_open(const char *w) {
    return !strcmp(w, "if") || !strcmp(w, "for") || !strcmp(w, "while");
}

static int is_close(const char *w) {
    return !strcmp(w, "fi") || !strcmp(w, "done");
}

/*
 * Cherche à partir de la ligne i+1 la ligne dont le premier mot est a (ou b) au
 * même niveau d'imbrication : on compte la profondeur en incrémentant à chaque
 * if/for/while et en décrémentant à chaque fi/done. Retourne -1 si introuvable.
 */
static int find_end(int i, int hi, const char *a, const char *b) {
    int depth = 0;
    char w[64];
    for (int j = i + 1; j < hi; j++) {
        word0(L[j], w);
        if (depth == 0) {
            if (!strcmp(w, a) || (b && !strcmp(w, b))) return j;
            if (is_close(w)) return -1;
        }
        if (is_open(w))
            depth++;
        else if (is_close(w))
            depth--;
    }
    return -1;
}

// Affiche une erreur de syntaxe avec le numéro de ligne du fichier et arrête le script.
static int syntax(int i, const char *msg) {
    fprintf(stderr, "ocsh: line %d: syntax error: %s\n", LN[i < NL ? i : NL - 1], msg);
    fatal = 1;
    return 2;
}

// Appelée après chaque tour de boucle : retourne 1 si un break demande de sortir ;
// un continue passe simplement au tour suivant.
static int loop_end(void) {
    if (loop_flag == 1) {
        loop_flag = 0;
        return 1;
    }
    loop_flag = 0;
    return 0;
}

/*
 * Interprète les lignes lo à hi-1 et retourne le dernier code de retour.
 * Les blocs if / for / while s'exécutent par appels récursifs sur leurs lignes.
 */
static int exec_range(int lo, int hi) {
    int st = last_status, i = lo;
    char w[64];
    while (i < hi && running && !loop_flag && !fatal) {
        const char *ln = L[i];
        word0(ln, w);
        // if : on cherche le fi correspondant, puis le else éventuel. Le mot then doit être
        // sur la ligne suivante. La condition est une commande vraie si elle renvoie 0.
        if (!strcmp(w, "if")) {
            int fi = find_end(i, hi, "fi", NULL);
            if (fi < 0) return syntax(i, "missing 'fi'");
            if (i + 1 >= fi || strcmp(L[i + 1], "then")) return syntax(i, "missing 'then'");
            int el = find_end(i + 1, fi, "else", NULL);
            if (execute_line(ln + 2) == 0)
                st = exec_range(i + 2, el < 0 ? fi : el);
            else if (el >= 0)
                st = exec_range(el + 1, fi);
            i = fi + 1;
        // for et while : on cherche le done correspondant ; le mot do doit suivre.
        } else if (!strcmp(w, "for") || !strcmp(w, "while")) {
            int isfor = w[0] == 'f';
            int done = find_end(i, hi, "done", NULL);
            if (done < 0) return syntax(i, "missing 'done'");
            if (i + 1 >= done || strcmp(L[i + 1], "do")) return syntax(i, "missing 'do'");
            char ex[MAXL], *items[MAXA];
            int q[MAXA], ni = 0;
            if (isfor) {
                // for : la liste est développée une seule fois, au début de la boucle.
                expand(ln, ex);
                ni = tokenize(ex, items, q);
                if (ni < 3 || strcmp(items[2], "in")) return syntax(i, "expected 'for NAME in LIST'");
            }
            loop_depth++;
            // for : un tour par valeur de la liste (items[3...]). while : on boucle jusqu'à ce que
            // la condition devienne fausse.
            for (int k = 3; isfor ? k < ni : 1; k++) {
                if (fatal || !running) break;
                if (isfor)
                    // La variable de boucle reçoit la valeur courante.
                    setenv(items[1], items[k], 1);
                else if (execute_line(ln + 5) != 0)
                    break;
                st = exec_range(i + 2, done);
                if (loop_end()) break;
            }
            loop_depth--;
            i = done + 1;
        // break / continue : interdits hors d'une boucle ; sinon on lève un drapeau que les
        // boucles lisent après chaque tour.
        } else if (!strcmp(w, "break") || !strcmp(w, "continue")) {
            if (!loop_depth) return syntax(i, "break/continue outside a loop");
            loop_flag = w[0] == 'b' ? 1 : 2;
            i++;
        } else if (!strcmp(w, "fi") || !strcmp(w, "done") || !strcmp(w, "else") || !strcmp(w, "then") ||
                   !strcmp(w, "do"))
            return syntax(i, "unexpected keyword");
        else {
            // Toute autre ligne est une commande ordinaire (pipes, redirections, variables...).
            st = execute_line(ln);
            i++;
        }
    }
    return st;
}

// Ajoute une ligne au tableau des lignes du script (le tableau grandit si besoin).
static void push(const char *s, int num, int *cap) {
    if (NL == *cap) {
        *cap = *cap ? *cap * 2 : 64;
        L = realloc(L, (size_t)*cap * sizeof *L);
        LN = realloc(LN, (size_t)*cap * sizeof *LN);
    }
    L[NL] = strdup(s);
    LN[NL++] = num;
}

/*
 * Lit le fichier, prépare les lignes puis lance l'interprétation.
 * Une ligne se terminant par "; then" ou "; do" est coupée en deux lignes.
 * Retourne le dernier code de retour, 2 en cas d'erreur de syntaxe, 127 si le
 * fichier est introuvable.
 */
int run_script(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        perror(path);
        return 127;
    }
    char line[MAXL];
    int num = 0, cap = 0;
    while (fgets(line, sizeof line, f)) {
        num++;
        size_t n = strcspn(line, "\n");
        line[n] = '\0';
        while (n && isspace((unsigned char)line[n - 1])) line[--n] = '\0';
        char *s = line;
        while (isspace((unsigned char)*s)) s++;
        if (!*s || *s == '#') continue;
        n = strlen(s);
        const char *suffix = NULL;
        if (n > 6 && !strcmp(s + n - 6, "; then"))
            suffix = "then";
        else if (n > 4 && !strcmp(s + n - 4, "; do"))
            suffix = "do";
        if (suffix) s[n - (suffix[0] == 't' ? 6 : 4)] = '\0';
        push(s, num, &cap);
        if (suffix) push(suffix, num, &cap);
    }
    fclose(f);
    exec_range(0, NL);
    return fatal ? 2 : last_status;
}
