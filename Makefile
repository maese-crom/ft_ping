NAME		= ft_ping

CC			= cc
CFLAGS		= -Wall -Wextra -Werror

INCLUDES	= -Iincludes

SRCS_DIR	= srcs
OBJS_DIR	= objs

SRCS		= main.c setup.c printers.c stats.c packet_manager.c

OBJS		= $(addprefix $(OBJS_DIR)/, $(SRCS:.c=.o))

all: $(NAME)

$(NAME): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(NAME) -lm

$(OBJS_DIR)/%.o: $(SRCS_DIR)/%.c | $(OBJS_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJS_DIR):
	mkdir -p $(OBJS_DIR)

clean:
	rm -rf $(OBJS_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

claude:
	claude --resume fa011645-3607-46c5-9acc-98c19411fd54

.PHONY: all clean fclean re claude
