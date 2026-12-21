#ifndef SHELL_H

#define SHELL_H

// Allows up to 1023 characters before the newline

#define INPUT_SIZE 1024

// Allow up to 32 commands, so up to 31 pipes
#define MAX_COMMANDS 32

// Count the program name in the 64 tokens for each command
// keep one extra pointer for the NULL required by execvp
#define MAX_ARGUMENTS 64

// Read input and keep returning to the prompt until exit or EOF
int main(void);

// split the line and return the command count, or -1 for invalid input
int parse(char input[], char *commands[MAX_COMMANDS][MAX_ARGUMENTS + 1]);

// Connect the commands with pipes and wait for every child
void execute(char *commands[MAX_COMMANDS][MAX_ARGUMENTS + 1], int command_count);

#endif
