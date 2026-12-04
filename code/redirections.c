/*
 * redirections.c : redirections d'entrée/sortie (jalon 2).
 *
 *   cmd > fichier   : la sortie standard écrase le fichier
 *   cmd >> fichier  : la sortie standard est ajoutée à la fin du fichier
 *   cmd < fichier   : l'entrée standard est lue dans le fichier
 * On ouvre le fichier avec open() puis dup2() le place à la place du descripteur
 * 0 (stdin) ou 1 (stdout) : le programme ne sait même pas qu'il écrit dans un fichier.
 */
#include "shell.h"

/*
 * Applique toutes les redirections de args, puis retire les opérateurs et les noms
 * de fichiers du tableau. Appelée dans le processus FILS, avant execvp : le shell
 * lui-même garde donc ses descripteurs normaux. Plusieurs redirections sont permises.
 * Retourne 0, ou -1 si un fichier manque ou ne peut pas être ouvert.
 */
int redirect(char **args, int *quoted) {
    int w = 0;
    for (int i = 0; args[i]; i++) {
        int app = !quoted[i] && !strcmp(args[i], ">>");
        int out = !quoted[i] && !strcmp(args[i], ">");
        int in = !quoted[i] && !strcmp(args[i], "<");
        if (app || out || in) {
            if (!args[i + 1]) {
                fprintf(stderr, "ocsh: missing file after %s\n", args[i]);
                return -1;
            }
            // Lecture seule pour <, sinon écriture avec création ; >> ajoute, > écrase.
            int fl = in ? O_RDONLY : O_WRONLY | O_CREAT | (app ? O_APPEND : O_TRUNC);
            int fd = open(args[i + 1], fl, 0644);
            if (fd < 0) {
                perror(args[i + 1]);
                return -1;
            }
            // Le fichier remplace l'entrée ou la sortie standard.
            dup2(fd, in ? STDIN_FILENO : STDOUT_FILENO);
            close(fd);
            i++;
            continue;
        }
        args[w] = args[i];
        quoted[w++] = quoted[i];
    }
    args[w] = NULL;
    return 0;
}
