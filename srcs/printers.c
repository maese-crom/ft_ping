#include "ft_ping.h"

void    print_header(t_ping *config)
{
    printf("PING %s (%s): %d data bytes\n", config->dest_addr_arg, config->resolved_ip, PAYLOAD_LEN);
}

void    print_response(t_ping *config, char *packet, int sequence, int recv_bytes)
{
	ft_iphdr *ip_hdr = (ft_iphdr *)packet;
	int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
    int datalen = recv_bytes - ip_header_len;
	double rtt = get_rtt_from_packet(packet);

	printf("%d bytes from %s: icmp_seq=%u", datalen, config->resolved_ip, sequence);
	printf(" ttl=%d", ip_hdr->ttl);
	printf(" time=%.3f ms", rtt);
	printf("\n");
}

void    print_stats(t_ping *config, int sequence)
{
	printf("\n--- %s ping statistics ---\n", config->dest_addr_arg);
	printf("%d packets transmitted, ", sequence);
	printf("%d packets received, ", config->stats.rcv_packets);
	if (sequence)
		printf("%d%% packet loss", ((sequence - config->stats.rcv_packets) * 100) / sequence);
	printf("\n");

    if (config->stats.rcv_packets == 0) return;
	float min = config->stats.rtt_min;
	float avg = config->stats.rtt_sum / config->stats.rcv_packets;
	float max = config->stats.rtt_max;
	float stddev = sqrt((config->stats.rtt_sum_sq / config->stats.rcv_packets) - (avg * avg));

	printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n",
			min, avg, max, stddev);
}

void    print_error(int type, const char *context)
{
    switch (type)
    {
        case (INVALID_OPT):
            fprintf(stderr, "ft_ping: invalid option -- '%c'\n", optopt); break;
        case (MISSING_OPERAND):
            fprintf(stderr, "ft_ping: missing operand\n"); break;
        case (EXTRA_OPERAND):
            fprintf(stderr, "ft_ping: extra operand: '%s'\n", context); break;
        case (MISC_ERROR):
            fprintf(stderr, "ft_ping: Fatal error: %s\n", strerror(errno)); exit(1); break;
        case (NO_PRIVILEGE):
             fprintf(stderr, "ft_ping: Lacking privilege for icmp socket.\n"); exit(1); break;
        case (GAI_STRERROR):
            fprintf(stderr, "ft_ping: %s\n", context); exit(1); break;
    }
    fprintf(stderr, "Usage: ft_ping [-v] [-?] HOST\n");
    exit(1);
}

void print_help(void)
{
    if (optopt != '?') print_error(INVALID_OPT, "");

    printf("Usage: ft_ping [-v] [-?] HOST\n"
        "Send ICMP ECHO_REQUEST packets to network hosts.\n"
        "\n"
        "  -v\tverbose output\n"
        "  -?\tgive this help list\n");
    
    exit(0);
}

void print_verbose(t_ping *config, char *packet, int recv_bytes)
{
    if (config->opt_v == false)
        return;
    

    ft_iphdr *ip_hdr = (ft_iphdr *)packet;
	int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
	ft_icmphdr *icmp_hdr = (ft_icmphdr *)(packet + ip_header_len);
    struct in_addr addr;
    addr.s_addr = ip_hdr->saddr;

    int datalen = recv_bytes - ip_header_len;
    printf("%d bytes from %s: ", datalen, inet_ntoa(addr));

    static const t_icmp_msg icmp_messages[] =
    {
        {3, 0, "Net Unreachable"},
        {3, 1, "Host Unreachable"},
        {3, 2, "Protocol Unreachable"},
        {3, 3, "Port Unreachable"},
        {11, 0, "Time to live exceeded"},
    };
    for (int i = 0; i < 5 ; i++)
    {
        t_icmp_msg msg = icmp_messages[i];
        if (msg.type == icmp_hdr->type && msg.code == icmp_hdr->code)
        {
            printf("%s\n", msg.msg);
            return ;
        }
    }
    printf("Unknown Code: type=%d code=%d\n", icmp_hdr->type, icmp_hdr->code);
}