#ifndef FT_PING_H
# define FT_PING_H

#include <unistd.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <errno.h>
#include <netinet/ip_icmp.h>
#include <sys/time.h>
#include <math.h>

#define PAYLOAD_LEN 56

typedef enum e_errcode
{
    INVALID_OPT,
    MISSING_OPERAND,
    EXTRA_OPERAND,
    MISC_ERROR,
	NO_PRIVILEGE,
    GAI_STRERROR
} t_errcode;

typedef enum e_validation
{
    VALID_REPLY,
    TIMEOUT,
    NOT_MINE,
    ICMP_ERROR
} t_validation;

typedef struct s_icmp_msg
{
    int         type;
    int         code;
    char        *msg;
} t_icmp_msg;

typedef struct s_icmphdr
{
    uint8_t     type;
    uint8_t     code;
    uint16_t    checksum;
    union
    {
        struct
        {
            uint16_t id;
            uint16_t sequence;
        } echo;
        uint32_t gateway;
        struct
        {
            uint16_t _unused;
            uint16_t mtu;
        } frag;
    } un;
} ft_icmphdr;

typedef struct s_iphdr
{
    uint8_t     version_ihl;
    uint8_t     tos;
    uint16_t    tot_len;
    uint16_t    id;
    uint16_t    frag_off;
    uint8_t     ttl;
    uint8_t     protocol;
    uint16_t    check;
    uint32_t    saddr;
    uint32_t    daddr;
} ft_iphdr;

typedef struct s_stats
{
	int rcv_packets;
	double rtt_sum;
	double rtt_sum_sq;
	double rtt_min;
	double rtt_max;
} t_stats;

typedef struct s_ping
{
    bool opt_v;
    char *dest_addr_arg;
	char resolved_ip[128];
    struct sockaddr_in dest_addr;
    int sockfd;
	t_stats stats;
} t_ping;

int     	main(int argc, char **argv);
void    	setup(t_ping *config, int argc, char **argv);

void		build_packet(char *packet, int sequence);
void		send_packet(t_ping *config, char *packet);
int			receive_packet(t_ping *config, char *packet, int *recv);
int     	validate_packet(char *packet, int expected_seq);
uint16_t	ft_checksum(void *data, int len);

void		print_help(void);
void    	print_error(int type, const char *context);
void		print_header(t_ping *config);
void		print_response(t_ping *config, char *packet, int sequence, int recv_bytes);
void		print_stats(t_ping *config, int sequence);
void		print_verbose(t_ping *config, char *packet, int recv_bytes);

double		get_rtt_from_packet(char *packet);
void		update_stats(t_stats *stats, char *packet);

#endif
