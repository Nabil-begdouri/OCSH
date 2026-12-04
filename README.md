# OCSH — Operating System Command Shell

Mini-shell en C réalisé pour le cours de Systèmes d'Exploitation (UIR / ESIN, Pr. Ilias Tougui).

OCSH lit des commandes, les exécute avec `fork` / `execvp`, relie les processus par des tubes (`->`), gère l'arrière-plan et les signaux, et exécute des scripts (`if`, `for`, `while`).

## Équipe (groupe NAT)

| Membre | Jalons | Branche |
|---|---|---|
| Nabil Ghannam Begdouri | 1 (boucle du shell) et 4 (variables) | `feature/shell` |
| Taha Zahiri | 2 (builtins, redirections) et 5 (substitution, `.ocshrc`, historique, complétion) | `feature/builtins` |
| Adam Allabouch | 3 (pipes, arrière-plan, signaux) et 6 (mode script) | `feature/pipes` |

## Compilation et lancement

Prérequis : `gcc`, `make` et la bibliothèque readline.

```
sudo apt install -y build-essential libreadline-dev
make
./ocsh                  # mode interactif
./ocsh script.ocsh      # mode script
```

## Commandes

| Commande | Rôle |
|---|---|
| `go [dossier]` | changer de dossier (`cd`) |
| `path` | afficher le dossier courant (`pwd`) |
| `say texte` | afficher du texte (`echo`) |
| `list`, `show`, `copy`, `move`, `del` | `ls`, `cat`, `cp`, `mv`, `rm` |
| `newdir`, `newfile` | `mkdir`, `touch` |
| `past` | historique |
| `info` | aide |
| `osinfo` | informations sur le cours |
| `export NOM=valeur` ou `NOM=valeur` | définir une variable |
| `quit` | quitter |

Toute autre commande est lancée comme programme externe.

## Syntaxe

| Élément | Exemple |
|---|---|
| Pipe | `list -> grep txt -> wc -l` |
| Redirections | `say hello > f.txt`, `say plus >> f.txt`, `sort < f.txt > o.txt` |
| Arrière-plan | `sleep 10 &` (affiche `[1] PID`, puis `Done`) |
| Variables | `$NOM`, `${NOM}`, `$?` (dernier code), `$!` (dernier PID en arrière-plan) |
| Arithmétique | `$((2+3))`, `$((x*2+1))` |
| Substitution | `$(path)`, `` `path` `` |
| Guillemets | `say "a   b"` garde les espaces ; `'$HOME'` n'est pas développé |
| Fichier de configuration | `~/.ocshrc`, exécuté au démarrage |

## Mode script

```
for f in a b c
do
  echo item $f
done
i=0
while test $i -lt 3
do
  i=$((i+1))
done
if test -f /etc/passwd
then
  echo oui
else
  echo non
fi
```

`break` et `continue` fonctionnent dans les boucles. Une condition est vraie si la commande renvoie 0. Une erreur de syntaxe affiche `ocsh: line N: syntax error: ...` et le script se termine avec le code 2.

## Fonctionnement

Pour chaque ligne, `execute_line` (`main.c`) fait :

1. développer `$(...)`, les backticks, `$((...))` et les variables (`variables.c`, `extras.c`) ;
2. repérer le `&` final ;
3. découper la ligne aux `->` ;
4. exécuter directement `go`, `export`, `quit` et les affectations (ils modifient le shell), sinon lancer le pipeline (`pipes.c`) : un `fork` par commande, `pipe` + `dup2` entre elles, redirections et builtins dans le fils.

Signaux : le shell ignore SIGINT, les commandes au premier plan le rétablissent (Ctrl+C les tue sans tuer le shell, code 130). SIGCHLD récolte les jobs en arrière-plan, donc pas de zombies.

## Organisation du code

| Fichier | Contenu | Jalon |
|---|---|---|
| `code/shell.h` | en-têtes et déclarations partagées | — |
| `code/main.c` | boucle readline, `execute_line`, découpage | 1 |
| `code/variables.c` | variables, arithmétique, guillemets | 4 |
| `code/builtins.c` | builtins et alias | 2 |
| `code/redirections.c` | `>`, `>>`, `<` | 2 |
| `code/extras.c` | `$(...)`, `.ocshrc`, complétion | 5 |
| `code/pipes.c` | pipes, arrière-plan, SIGCHLD, Ctrl+C | 3 |
| `code/script.c` | `if`, `for`, `while`, `break`, `continue` | 6 |

## Structure du dépôt

```
code/            code source C commenté + scripts
  tests/         run_tests.sh, test_signaux.py, demo.ocsh
Makefile         compilation (make) et tests (make test)
README.md        ce fichier
rapport.pdf      rapport du projet
demo.mp4         vidéo de démonstration
```

## Tests

```
make test
```

lance `code/tests/run_tests.sh` (28 vérifications sur les six jalons) et `code/tests/test_signaux.py` (Ctrl+C et arrière-plan dans un pseudo-terminal). La démo en script est `code/tests/demo.ocsh` : `./ocsh code/tests/demo.ocsh`.

## Limites

Pas de `;` comme séparateur de commandes, ni de `2>`, `&&`, `||`. Les opérateurs de redirection doivent être entourés d'espaces. Pas de contrôle de jobs (`jobs`, `fg`, `bg`, Ctrl+Z).
