CC = gcc
CFLAGS = -Wall -Wextra -std=c11
SRC = code/main.c code/variables.c code/builtins.c code/redirections.c code/extras.c code/pipes.c code/script.c
ocsh: $(SRC) code/shell.h
	$(CC) $(CFLAGS) -o ocsh $(SRC) -lreadline
test: ocsh
	./code/tests/run_tests.sh
	python3 code/tests/test_signaux.py
clean:
	rm -f ocsh
