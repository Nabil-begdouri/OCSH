/*
 * variables.c : développement des variables et de l'arithmétique (jalon 4).
 *
 * expand() recopie la ligne en remplaçant : $VAR, ${VAR}, $? (dernier code de
 * retour), $! (dernier PID en arrière-plan), $((expression)) et, en appelant
 * capture() (extras.c), $(commande) et `commande`.
 * Dans des guillemets simples, rien n'est développé.
 */
#include "shell.h"

// Ajoute n caractères de s à la sortie o, sans jamais dépasser la taille du tampon.
static void ap(char *o, size_t *j, const char *s, size_t n) {
    if (*j + n > MAXL - 1) n = MAXL - 1 - *j;
    memcpy(o + *j, s, n);
    *j += n;
}

// Saute les espaces dans l'expression arithmétique.
static void ws(const char **p) {
    while (isspace((unsigned char)**p)) (*p)++;
}

/*
 * Calcul arithmétique par descente récursive (priorités usuelles) :
 *   expr := term { (+|-) term }
 *   term := atom { (*|/|%) atom }
 *   atom := nombre | ( expr ) | -atom | +atom | nom_de_variable
 * Une variable inconnue ou non numérique vaut 0. Déclaration anticipée car
 * atom() et expr() s'appellent mutuellement.
 */
static long expr(const char **p);

// atom : un nombre, une parenthèse, un signe unaire ou une variable.
static long atom(const char **p) {
    ws(p);
    if (**p == '(') {
        (*p)++;
        long v = expr(p);
        ws(p);
        if (**p == ')') (*p)++;
        return v;
    }
    if (**p == '-' || **p == '+') {
        int neg = *(*p)++ == '-';
        long v = atom(p);
        return neg ? -v : v;
    }
    if (isdigit((unsigned char)**p)) return strtol(*p, (char **)p, 10);
    if (**p == '$') (*p)++;
    char n[128];
    size_t k = 0;
    while ((isalnum((unsigned char)**p) || **p == '_') && k < sizeof n - 1) n[k++] = *(*p)++;
    n[k] = '\0';
    const char *v = k ? getenv(n) : NULL;
    return v ? strtol(v, NULL, 10) : 0;
}

// term : multiplication, division et modulo (division par zéro signalée).
static long term(const char **p) {
    long v = atom(p);
    for (;;) {
        ws(p);
        char c = **p;
        if (c != '*' && c != '/' && c != '%') return v;
        (*p)++;
        long r = atom(p);
        if (c == '*')
            v *= r;
        else if (r == 0) {
            fprintf(stderr, "ocsh: division by zero\n");
            v = 0;
        } else
            v = c == '/' ? v / r : v % r;
    }
}

// expr : addition et soustraction.
static long expr(const char **p) {
    long v = term(p);
    for (;;) {
        ws(p);
        char c = **p;
        if (c != '+' && c != '-') return v;
        (*p)++;
        long r = term(p);
        v = c == '+' ? v + r : v - r;
    }
}

// Trouve la parenthèse fermante qui correspond à une parenthèse ouverte (en tenant
// compte de l'imbrication). k pointe juste après la parenthèse ouvrante.
static size_t match_paren(const char *s, size_t k) {
    int d = 1;
    while (s[k]) {
        if (s[k] == '(')
            d++;
        else if (s[k] == ')' && --d == 0)
            return k;
        k++;
    }
    return k;
}

/*
 * Recopie in dans out en appliquant tous les développements. Les guillemets
 * simples bloquent les développements ; les guillemets doubles les autorisent.
 */
void expand(const char *in, char *out) {
    size_t i = 0, j = 0;
    char q = 0, t[MAXL];
    while (in[i] && j < MAXL - 2) {
        char c = in[i];
        // Dans des guillemets simples : copie littérale jusqu'au guillemet fermant.
        if (q == '\'') {
            if (c == '\'') q = 0;
            out[j++] = in[i++];
        } else if (c == '\'') {
            q = c;
            out[j++] = in[i++];
        } else if (c == '"') {
            q = q ? 0 : '"';
            out[j++] = in[i++];
        } else if (c == '\\' && in[i + 1]) {
            out[j++] = in[i++];
            out[j++] = in[i++];
        // Substitution avec backticks : on exécute la commande et on insère sa sortie.
        } else if (c == '`') {
            size_t k = i + 1;
            while (in[k] && in[k] != '`') k++;
            snprintf(t, sizeof t, "%.*s", (int)(k - i - 1), in + i + 1);
            char *r = capture(t);
            ap(out, &j, r, strlen(r));
            free(r);
            i = in[k] ? k + 1 : k;
        // $(( ... )) = arithmétique ; $( ... ) = substitution de commande.
        } else if (c == '$' && in[i + 1] == '(') {
            size_t k = match_paren(in, i + 2);
            if (in[i + 2] == '(' && k > i + 3) {
                snprintf(t, sizeof t, "%.*s", (int)(k - 1 - (i + 3)), in + i + 3);
                const char *p = t;
                char num[32];
                snprintf(num, sizeof num, "%ld", expr(&p));
                ap(out, &j, num, strlen(num));
            } else {
                snprintf(t, sizeof t, "%.*s", (int)(k - (i + 2)), in + i + 2);
                char *r = capture(t);
                ap(out, &j, r, strlen(r));
                free(r);
            }
            i = in[k] ? k + 1 : k;
        // $? = code de la dernière commande ; $! = PID du dernier job en arrière-plan.
        } else if (c == '$' && (in[i + 1] == '?' || in[i + 1] == '!')) {
            char num[32];
            snprintf(num, sizeof num, "%ld", (long)(in[i + 1] == '?' ? last_status : last_bg));
            ap(out, &j, num, strlen(num));
            i += 2;
        // $NOM ou ${NOM} : valeur prise dans l'environnement (getenv) ; vide si inconnue.
        } else if (c == '$' && (in[i + 1] == '{' || isalpha((unsigned char)in[i + 1]) || in[i + 1] == '_')) {
            size_t k = i + 1, s0;
            char nm[128];
            if (in[k] == '{') {
                s0 = ++k;
                while (in[k] && in[k] != '}') k++;
                snprintf(nm, sizeof nm, "%.*s", (int)(k - s0), in + s0);
                i = in[k] ? k + 1 : k;
            } else {
                s0 = k;
                while (isalnum((unsigned char)in[k]) || in[k] == '_') k++;
                snprintf(nm, sizeof nm, "%.*s", (int)(k - s0), in + s0);
                i = k;
            }
            const char *v = getenv(nm);
            if (v) ap(out, &j, v, strlen(v));
        } else
            out[j++] = in[i++];
    }
    out[j] = '\0';
}

/*
 * Vrai si a a la forme NOM=valeur avec un NOM valide (lettre ou '_', puis lettres,
 * chiffres ou '_'). Sert pour export NOM=valeur et pour l'affectation simple.
 */
int valid_assign(const char *a) {
    const char *e = strchr(a, '=');
    if (!e || e == a || !(isalpha((unsigned char)*a) || *a == '_')) return 0;
    for (const char *p = a; p < e; p++)
        if (!(isalnum((unsigned char)*p) || *p == '_')) return 0;
    return 1;
}
