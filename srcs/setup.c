#include "ft_ping.h"

void	resolve_destination(t_ping *config)
{
	struct addrinfo hints;
	struct addrinfo *res;

	memset(&hints, 0, sizeof(struct addrinfo));

	hints.ai_family = AF_INET;
	hints.ai_flags = AI_CANONNAME;

	int gai_res = getaddrinfo(config->dest_addr_arg, NULL, &hints, &res);
	if (gai_res != 0)
		print_error(GAI_STRERROR, "unknown host");
    memcpy(&config->dest_addr, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    strcpy(config->resolved_ip, inet_ntoa(config->dest_addr.sin_addr));
}

void set_socket(t_ping *config)
{
    config->sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (config->sockfd == -1)
    {
        if (errno == EPERM || errno == EACCES)
            print_error(NO_PRIVILEGE, "");
        else
            print_error(MISC_ERROR, "");
    }

    struct timeval timeout;
    timeout.tv_sec = 1;
    timeout.tv_usec = 0;
    if (setsockopt(config->sockfd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == -1)
        print_error(MISC_ERROR, strerror(errno));
}

void setup(t_ping *config, int argc, char **argv)
{
    opterr = 0;
	memset(config, 0, sizeof(*config));
    config->stats.rtt_min = 999999.0;

	int opt;
	while ((opt = getopt(argc, argv, "v")) != -1)
	{
		switch (opt)
		{
			case 'v': config->opt_v = true; break;
			case '?': print_help()        ; break;
		}
	}

    if (!argv[optind]) print_error(MISSING_OPERAND, "");
    if (argv[optind + 1]) print_error(EXTRA_OPERAND, argv[optind + 1]);
    config->dest_addr_arg = argv[optind];
    set_socket(config);
    resolve_destination(config);
}
