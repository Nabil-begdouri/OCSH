/*
 * shell.h : en-tête commun à tous les fichiers du shell OCSH.
 *
 * Il regroupe les inclusions système, les constantes et les déclarations des
 * fonctions partagées entre les modules. Chaque .c commence par l'inclure.
 *
 * Répartition des modules :
 *   main.c (jalon 1), variables.c (4), builtins.c et redirections.c (2),
 *   extras.c (5), pipes.c (3), script.c (6).
 */
#define _POSIX_C_SOURCE 200809L

#ifndef SHELL_H

#define SHELL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <readline/readline.h>
#include <readline/history.h>

// Tailles maximales : longueur d'une ligne, nombre d'arguments, nombre de commandes
// dans un pipeline.
#define MAXL 4096
#define MAXA 128
#define MAXC 16

// État global du shell (défini dans main.c) :
// last_status = code de retour de la dernière commande ($?),
// running = 0 quand l'utilisateur tape quit, pour arrêter la boucle.
extern int last_status, running;

// PID du dernier processus lancé en arrière-plan ($!).
extern pid_t last_bg;

// --- main.c (jalon 1) : exécution d'une ligne et analyse syntaxique ---
int execute_line(const char *line);

int tokenize(char *s, char **args, int *quoted);

int split_pipeline(char *s, char **cmds);

// --- variables.c (jalon 4) : développement de $VAR, $?, $!, $((...)) ---
void expand(const char *in, char *out);

int valid_assign(const char *a);

// --- redirections.c (jalon 2) : > >> < ---
int redirect(char **args, int *quoted);

// --- builtins.c (jalon 2) : commandes internes et alias ---
int is_state_builtin(char **a);

int state_builtin(char **a);

int run_builtin(char **a);

// --- extras.c (jalon 5) : substitution $(...), .ocshrc, complétion ---
char *capture(const char *cmd);

void load_rc(void);

void setup_completion(void);

// --- pipes.c (jalon 3) : pipes ->, arrière-plan &, signaux ---
int run_pipeline(char **cmds, int nc, int bg, const char *label);

void notify_done(void);

void setup_signals(void);

// --- script.c (jalon 6) : mode script (if / for / while) ---
int run_script(const char *path);

#endif
