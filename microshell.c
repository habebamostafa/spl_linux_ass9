#include <stdio.h>
#include <stdbool.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>

#define BUFFER_SIZE 16000
#define PATH_SIZE 8000

void handle_dollar_sign(char* input, char** local_vars)
{
    char* dollar_pos;
    while ((dollar_pos = strchr(input, '$')) != NULL)
    {
        char* var_name = dollar_pos + 1;
        bool found = false;

        for (int i = 0; local_vars[i] != NULL; i++)
        {
            char* equals_pos = strchr(local_vars[i], '=');
            if (equals_pos != NULL)
            {
                int name_len = equals_pos - local_vars[i];
                char name[name_len + 1];
                strncpy(name, local_vars[i], name_len);
                name[name_len] = '\0';

                if (strncmp(var_name, name, strlen(name)) == 0 && 
                    (var_name[strlen(name)] == ' ' || var_name[strlen(name)] == '\0'))
                {
                    found = true;
                    char* value = equals_pos + 1;

                    char temp[BUFFER_SIZE];
                    strcpy(temp, dollar_pos + strlen(name) + 1);
                    strcpy(dollar_pos, value);
                    strcat(input, temp);
                    break;
                }
            }
        }

        if (!found)
        {
            char* end = var_name;
            while (*end != ' ' && *end != '\0') end++;
            memmove(dollar_pos, end, strlen(end) + 1);
        }
    }
}

int microshell_main(int argc, char *argv[]) 
{
    if (argc > 1)
    {
        printf("Usage: Nano Shell doesn't accept arguments\n");
        return -1;
    }

    int saved_stdin = dup(STDIN_FILENO);
    int saved_stdout = dup(STDOUT_FILENO);
    int saved_stderr = dup(STDERR_FILENO);

    char input[BUFFER_SIZE];
    char** local_vars = (char**)malloc(sizeof(char*));
    local_vars[0] = NULL;
    int exit_code = 0;

    while (true)
    {
        dup2(saved_stdin, STDIN_FILENO);
        dup2(saved_stdout, STDOUT_FILENO);
        dup2(saved_stderr, STDERR_FILENO);

        printf("MicroSha >> ");
        fflush(stdout);
        
        if (fgets(input, BUFFER_SIZE, stdin) == NULL) break;
        input[strcspn(input, "\n")] = '\0';
        
        if (strlen(input) == 0) continue;
        
        handle_dollar_sign(input, local_vars);

        // Tokenize input
        char* tokens[100];
        int token_count = 0;
        char input_copy[BUFFER_SIZE];
        strcpy(input_copy, input);
        char* token = strtok(input_copy, " ");
        
        while (token != NULL && token_count < 99)
        {
            tokens[token_count] = (char*)malloc(strlen(token) + 1);
            strcpy(tokens[token_count], token);
            token_count++;
            token = strtok(NULL, " ");
        }
        tokens[token_count] = NULL;

        // Handle I/O redirection
        bool redirect_ok = true;
        for (int i = 0; i < token_count; i++)
        {
            int fd;
            if (strcmp(tokens[i], "<") == 0 && i + 1 < token_count)
            {
                fd = open(tokens[i + 1], O_RDONLY);
                if (fd < 0)
                {
                    fprintf(stderr, "cannot access %s: No such file or directory\n", tokens[i + 1]);
                    redirect_ok = false;
                    break;
                }
                if (dup2(fd, STDIN_FILENO) < 0)
                {
                    fprintf(stderr, "Error: Failed to redirect the input\n");
                    redirect_ok = false;
                    close(fd);
                    break;
                }
                close(fd);
            }
            else if (strcmp(tokens[i], ">") == 0 && i + 1 < token_count)
            {
                fd = open(tokens[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd < 0)
                {
                    fprintf(stderr, "%s: Permission denied\n", tokens[i + 1]);
                    redirect_ok = false;
                    break;
                }
                if (dup2(fd, STDOUT_FILENO) < 0)
                {
                    fprintf(stderr, "Error: Failed to redirect the output\n");
                    redirect_ok = false;
                    close(fd);
                    break;
                }
                close(fd);
            }
            else if (strcmp(tokens[i], "2>") == 0 && i + 1 < token_count)
            {
                fd = open(tokens[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd < 0)
                {
                    fprintf(stderr, "%s: Permission denied\n", tokens[i + 1]);
                    redirect_ok = false;
                    break;
                }
                if (dup2(fd, STDERR_FILENO) < 0)
                {
                    fprintf(stderr, "Error: Failed to redirect the error\n");
                    redirect_ok = false;
                    close(fd);
                    break;
                }
                close(fd);
            }
        }

        if (!redirect_ok)
        {
            for (int i = 0; i < token_count; i++) free(tokens[i]);
            exit_code = -1;
            continue;
        }

        // Remove redirection tokens and their arguments
        int new_count = 0;
        for (int i = 0; i < token_count; i++)
        {
            if (strcmp(tokens[i], "<") == 0 || strcmp(tokens[i], ">") == 0 || 
                strcmp(tokens[i], "2>") == 0)
            {
                free(tokens[i]);
                if (i + 1 < token_count) free(tokens[i + 1]);
                i++;
            }
            else
            {
                tokens[new_count++] = tokens[i];
            }
        }
        tokens[new_count] = NULL;
        token_count = new_count;

        if (token_count == 0) 
        {
            for (int i = 0; i < token_count; i++) free(tokens[i]);
            continue;
        }

        // Handle variable assignment
        if (strchr(tokens[0], '=') != NULL)
        {
            char* equals_pos = strchr(tokens[0], '=');
            if (equals_pos == tokens[0] || equals_pos[1] == '\0')
            {
                printf("Error: Invalid assignment format\n");
                for (int i = 0; i < token_count; i++) free(tokens[i]);
                exit_code = -1;
                continue;
            }

            char* name = tokens[0];
            char* value = equals_pos + 1;
            *equals_pos = '\0';

            // Update or add variable
            int var_index = -1;
            for (int i = 0; local_vars[i] != NULL; i++)
            {
                if (strncmp(local_vars[i], name, strlen(name)) == 0 && 
                    local_vars[i][strlen(name)] == '=')
                {
                    var_index = i;
                    break;
                }
            }

            if (var_index == -1)
            {
                int count = 0;
                while (local_vars[count] != NULL) count++;
                
                local_vars = (char**)realloc(local_vars, sizeof(char*) * (count + 2));
                local_vars[count] = (char*)malloc(strlen(name) + strlen(value) + 2);
                sprintf(local_vars[count], "%s=%s", name, value);
                local_vars[count + 1] = NULL;
            }
            else
            {
                free(local_vars[var_index]);
                local_vars[var_index] = (char*)malloc(strlen(name) + strlen(value) + 2);
                sprintf(local_vars[var_index], "%s=%s", name, value);
            }
            
            for (int i = 0; i < token_count; i++) free(tokens[i]);
            continue;
        }

        // Built-in commands
        if (strcmp(tokens[0], "export") == 0)
        {
            if (token_count != 2)
            {
                printf("Usage: export VARIABLE\n");
                exit_code = -1;
            }
            else
            {
                char* var_value = NULL;
                for (int i = 0; local_vars[i] != NULL; i++)
                {
                    if (strncmp(local_vars[i], tokens[1], strlen(tokens[1])) == 0 && 
                        local_vars[i][strlen(tokens[1])] == '=')
                    {
                        var_value = local_vars[i];
                        break;
                    }
                }

                if (var_value == NULL || putenv(strdup(var_value)) != 0)
                {
                    printf("Export failed\n");
                    exit_code = -1;
                }
            }
        }
        else if (strcmp(tokens[0], "echo") == 0)
        {
            for (int i = 1; i < token_count; i++)
            {
                printf("%s%s", tokens[i], (i < token_count - 1) ? " " : "");
            }
            printf("\n");
        }
        else if (strcmp(tokens[0], "pwd") == 0)
        {
            char cwd[PATH_SIZE];
            if (getcwd(cwd, PATH_SIZE) == NULL)
            {
                perror("pwd failed");
                exit_code = 1;
            }
            else
            {
                printf("%s\n", cwd);
            }
        }
        else if (strcmp(tokens[0], "cd") == 0)
        {
            if (token_count != 2 || chdir(tokens[1]) != 0)
            {
                fprintf(stderr, "cd: %s: No such file or directory\n", tokens[1]);
                exit_code = 1;
            }
        }
        else if (strcmp(tokens[0], "exit") == 0)
        {
            printf("done\n");
            for (int i = 0; i < token_count; i++) free(tokens[i]);
            break;
        }
        else // External command
        {
            pid_t pid = fork();
            if (pid == 0)
            {
                char** exec_args = (char**)malloc(sizeof(char*) * (token_count + 1));
                for (int i = 0; i < token_count; i++)
                {
                    exec_args[i] = tokens[i];
                }
                exec_args[token_count] = NULL;
                
                execvp(tokens[0], exec_args);
                printf("%s: command not found\n", tokens[0]);
                free(exec_args);
                exit(127);
            }
            else if (pid > 0)
            {
                int status;
                waitpid(pid, &status, 0);
                exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
            }
            else
            {
                perror("fork failed");
                exit_code = 1;
            }
        }

        // Clean up tokens
        for (int i = 0; i < token_count; i++) free(tokens[i]);
    }

    // Cleanup
    for (int i = 0; local_vars[i] != NULL; i++) free(local_vars[i]);
    free(local_vars);
    
    close(saved_stdin);
    close(saved_stdout);
    close(saved_stderr);

    return exit_code;
}
