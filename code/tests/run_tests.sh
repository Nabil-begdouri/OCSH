#!/usr/bin/env bash
cd "$(dirname "$0")/../.." || exit 1
ROOT=$(pwd)
OCSH=$ROOT/ocsh
PASS=0
FAIL=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
check() {
    if [ "$2" = "$3" ]; then echo "  PASS  $1"; PASS=$((PASS+1)); else echo "  FAIL  $1 (attendu : $2, obtenu : $3)"; FAIL=$((FAIL+1)); fi
}
run() {
    printf '%s\n' "$1" > "$TMP/t.ocsh"
    (cd "$TMP" && timeout 15 "$OCSH" t.ocsh 2>&1 | tr '\n' ' ' | sed 's/ $//')
}
[ -x "$OCSH" ] || { echo "Lance make d'abord."; exit 1; }
echo "== Jalon 1 : commandes externes"
check "commande externe" "ok" "$(run 'echo ok')"
check "commande inconnue -> 127" "127" "$(run 'commande_inconnue_xyz
say $?' | sed 's/.* //')"
echo "== Jalon 2 : builtins, alias, redirections"
check "say" "a b c" "$(run 'say a b c')"
check "go et path" "/tmp" "$(run 'go /tmp
path')"
check "say > fichier / show" "hello" "$(run 'say hello > f.txt
show f.txt')"
check "say >> fichier" "a b" "$(run 'say a > f.txt
say b >> f.txt
show f.txt' | sed 's/ $//')"
check "redirection < et >" "x" "$(run 'say x > in.txt
show < in.txt > out.txt
show out.txt')"
check "newdir / newfile / list" "z" "$(run 'newdir d
newfile d/z
list d')"
check "osinfo" "Systèmes d’Exploitation -- UIR/ESIN" "$(run 'osinfo')"
echo "== Jalon 3 : pipes et arriere-plan"
check "pipe a 2 commandes" "3" "$(run 'say a b c -> wc -w')"
check "pipe a 3 commandes" "ABC" "$(run 'say abc -> tr a-z A-Z -> cat')"
check "pipeline vide refuse (code 2)" "2" "$(run 'say a ->
say $?' | sed 's/.* //')"
OUT=$(printf 'sleep 1 &\nsleep 2\nquit\n' | timeout 15 "$OCSH" 2>&1)
case "$OUT" in *"[1] "*Done*sleep*) echo "  PASS  & affiche [1] PID puis Done"; PASS=$((PASS+1)) ;; *) echo "  FAIL  & et Done : $OUT"; FAIL=$((FAIL+1)) ;; esac
echo "== Jalon 4 : variables"
check "export et \$VAR" "Taha Taha" "$(run 'export NAME=Taha
say $NAME ${NAME}')"
check "affectation x=5" "5" "$(run 'x=5
say $x')"
check "\$? apres une commande" "0" "$(run 'say ok
say $?' | sed 's/.* //')"
check "guillemets simples" '$HOME' "$(run "say '\$HOME'")"
echo "== Jalon 5 : substitution et arithmetique"
check "\$(...)" "Il y a 3 mots" "$(run 'say Il y a $(say a b c -> wc -w) mots')"
check "backticks" "bt" "$(run 'say `say bt`')"
check "\$((...))" "14" "$(run 'say $(( (2+3)*4 - 6 ))')"
echo "== Jalon 6 : mode script"
check "for / while / if / break / continue" "Hello World item a item b i=0 i=1 oui n=1 n=3" "$(run 'export NAME=World
echo Hello $NAME
for f in a b
do
  echo item $f
done
i=0
while test $i -lt 2
do
  echo i=$i
  i=$((i+1))
done
if test -f /etc/passwd
then
  echo oui
else
  echo non
fi
for n in 1 2 3 4 5
do
  if test $n -eq 2
  then
    continue
  fi
  if test $n -eq 4
  then
    break
  fi
  echo n=$n
done')"
check "if/else avec ; then" "else_ok" "$(run 'if test -f /nexiste/pas; then
  echo mauvais
else
  echo else_ok
fi')"
check "boucles imbriquees" "1x 1y 2x 2y" "$(run 'for a in 1 2
do
 for b in x y
 do
  echo $a$b
 done
done')"
printf 'if test 1 -eq 1\nthen\n echo oui\n' > "$TMP/e1.ocsh"
OUT=$("$OCSH" "$TMP/e1.ocsh" 2>&1); RC=$?
case "$OUT" in *"line 1"*) echo "  PASS  if sans fi : message avec numero de ligne"; PASS=$((PASS+1)) ;; *) echo "  FAIL  if sans fi : $OUT"; FAIL=$((FAIL+1)) ;; esac
check "if sans fi : code 2" "2" "$RC"
printf 'break\n' > "$TMP/e2.ocsh"
"$OCSH" "$TMP/e2.ocsh" >/dev/null 2>&1
check "break hors boucle : code 2" "2" "$?"
"$OCSH" /fichier/inexistant.ocsh >/dev/null 2>&1
check "script inexistant : code 127" "127" "$?"
check "demo.ocsh" "52a21dc334bca688d31f0ceb7c315618" "$("$OCSH" code/tests/demo.ocsh 2>&1 | md5sum | cut -c1-32)"
echo
echo "Resultat : $PASS reussis, $FAIL echoues"
[ "$FAIL" -eq 0 ]
