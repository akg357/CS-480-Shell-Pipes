#define _POSIX_C_SOURCE 200809L


#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include "shell.h"

// read one line at a time and only execute it after checking the syntax
int main(void)
{
    char input[INPUT_SIZE];

    char *commands[MAX_COMMANDS][MAX_ARGUMENTS + 1];

    int command_count;

    int next_character;
    // while true 
    while (1)
    {
        //print $>
        printf("$> ");

        fflush(stdout);

        // Stop cleanly when there is no more input
        if (fgets(input, sizeof(input), stdin) == NULL)
        {
            if (ferror(stdin))
            {

                perror("input");
                return 1;
            }
            // New line then break
            printf("\n");
            break;
        }

        //Check the next character when the buffer has no newline
        // Accept an exact fit, but discard the rest of an oversized line
        if (strchr(input, '\n') == NULL)
        {
            next_character = getchar();

            if (next_character != '\n' && next_character != EOF)
            {

                // while the next_character is not equal to the new line and
                // next_character not equal to EOF
                while (next_character != '\n' && next_character != EOF)
                {
                    next_character = getchar();

                }
                fprintf(stderr, "Input limit is %d characters\n", INPUT_SIZE - 1);

                continue;
            }
        }

        command_count = parse(input,commands);

        // if the command is less then or equal to 0 
        if (command_count <= 0)
        {
            continue;
        }

        // Only treat exit as termination when entered by itself

        if (command_count == 1 && strcmp(commands[0][0], "exit") == 0
            && commands[0][1] == NULL)
        {
            break;
        }

        execute(commands, command_count);
    }

    return 0;
}

// Store pointers into the input buffer instead of copying each word
// Finish checking the whole pipeline before starting any programs
int parse(char input[], char *commands[MAX_COMMANDS][MAX_ARGUMENTS + 1])
{
    int command_index = 0;
    int argument_count = 0;
    char *token;

    token = strtok(input, " \t\r\n");

    //If token is empty
    if (token == NULL)
    {
        return 0;
    }

    // while the token is not empty 
    while (token != NULL)
    {
        if (strcmp(token, "|") == 0)
        {
            // Reject a leading pipe or a pipe right after another pipe
            if (argument_count == 0)
            {
                fprintf(stderr, "Missing command before pipe\n");
                return -1;
            }

            // End this argument list before moving to the next command
            commands[command_index][argument_count] = NULL;
            if (command_index + 1 >= MAX_COMMANDS)
            {
                fprintf(stderr, "Command limit is %d\n", MAX_COMMANDS);
                return -1;
            }
            command_index++;
            argument_count = 0;
        }
        else
        {
            // Leave space for the final NULL pointer in every argument list
            if (argument_count >= MAX_ARGUMENTS)
            {
                fprintf(stderr, "Token limit per command is %d\n", MAX_ARGUMENTS);
                return -1;
            }
            commands[command_index][argument_count] = token;
            argument_count++;
        }

        token = strtok(NULL," \t\r\n");
    }

    // Reject a trailing pipe because there is no command after it
    if (argument_count == 0)
        
    {
        fprintf(stderr, "Missing command after pipe\n");
        return -1;
    }
    commands[command_index][argument_count] = NULL;
    return command_index + 1;
}

// Create all pipes first, start all children, then wait for the whole pipeline
void execute(char *commands[MAX_COMMANDS][MAX_ARGUMENTS + 1], int command_count)
{
    int pipe_fds[MAX_COMMANDS - 1][2];
    pid_t child_pids[MAX_COMMANDS];
    pid_t child_pid;
    int pipe_count = command_count - 1;
    int children_started = 0;
    int child_status;
    int command_index;
    int pipe_index;
    int cleanup_index;

    // Reserve every pipe before forking so each child can access the needed ends
    for (pipe_index = 0; pipe_index < pipe_count; pipe_index++)
    {
        if (pipe(pipe_fds[pipe_index]) == -1)
        {
            perror("pipe");

            // Close only the pipes that were successfully created
            for (cleanup_index = 0; cleanup_index < pipe_index; cleanup_index++)
            {
                close(pipe_fds[cleanup_index][0] );
                close(pipe_fds[cleanup_index] [1]);
            }
            return;
        }
    }

    for (command_index = 0; command_index < command_count; command_index++)
    {
        child_pid = fork();
        if (child_pid == -1)
        {
            perror("fork");

            // Stoop an incomplete pipeline, then still collect every started child
            for (cleanup_index = 0; cleanup_index < children_started; cleanup_index++)
            {
                kill(child_pids[cleanup_index], SIGKILL);
            }
            break;
        }

        if (child_pid == 0)
        {
            // Read from the previous pipe unless this is the first command
            // After closing stdin, dup uses that lowest available descriptor
            if (command_index > 0)
            {
                if (close(STDIN_FILENO) == -1
                    || dup(pipe_fds[command_index - 1][0]) == -1)
                {
                    perror("connect input");
                    _exit(1);
                }
            }

            // write to the next pipe unless this is the last command
            if (command_index < command_count - 1)
            {
                if (close(STDOUT_FILENO)  == -1
                    || dup(pipe_fds[command_index][1]) == -1)
                {
                    perror("connect output" );
                    _exit(1);
                }
            }

            // Keep the stdin and stdout connections, but close every original end
            // Leaving an extra write end open could prevent EOF in another child
            for (pipe_index = 0; pipe_index  < pipe_count; pipe_index++)
            {
                close(pipe_fds[pipe_index][0]);

                close(pipe_fds[pipe_index][1]);
            }

            execvp(commands[command_index][0],commands[command_index]);

            // Only reach here on an execution error, never return to the prompt
            perror(commands[command_index][0]);
            _exit(127);
        }

        // Save each PID so every specific child can be waited for later
        child_pids[children_started] = child_pid;
        children_started++;
    }

    // Close the parent's copies before waiting so readers can receive EOF
    // Keep the shell's own stdin and stdout connected as before
    for (pipe_index = 0; pipe_index < pipe_count; pipe_index++)
    {
        close(pipe_fds[pipe_index][0]);
        close(pipe_fds[pipe_index][1]);
    }

    // Start no waits until all children have had a chance to run together
    // Collect each child's status even if the last command already finished
    for (command_index = 0; command_index < children_started; command_index++)
    {
        while (waitpid(child_pids[command_index], &child_status, 0) == -1)
        {
            // Retry if a signal interrupted the wait
            if (errno != EINTR)
            {
                perror("waitpid");
                break;
            }
        }
    }
}
