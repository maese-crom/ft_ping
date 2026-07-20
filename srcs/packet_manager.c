#include "ft_ping.h"

uint16_t    ft_checksum(void *data, int len)
{
	uint32_t sum = 0;
	uint16_t *p = (uint16_t *)data;

	while (len > 1)
	{
		sum += *p;
		sum = (sum >> 16) + (sum & 0xFFFF);
		sum = (sum >> 16) + (sum & 0xFFFF);
		p++;
		len-= 2;
	}
	if (len == 1)
	{
		sum += *(uint8_t *)p;
    	sum = (sum >> 16) + (sum & 0xFFFF);
    	sum = (sum >> 16) + (sum & 0xFFFF);
	}
	
	return (~sum);
}

void    build_packet(char *packet, int sequence)
{
	struct timeval tv;
	gettimeofday(&tv, NULL);
	ft_icmphdr *hdr = (ft_icmphdr *)packet;
	
	memset(packet, 0, 64);
	memcpy(packet + 8, &tv, sizeof(tv));
	hdr->type = ICMP_ECHO;
	hdr->code = 0;
	hdr->un.echo.id = htons(getpid() & 0xFFFF);
	hdr->un.echo.sequence = htons(sequence);
	hdr->checksum = ft_checksum(packet, 64);
}

void    send_packet(t_ping *config, char *packet)
{
	int sent = sendto(config->sockfd, packet, 64, 0,
		(struct sockaddr *)&config->dest_addr, sizeof(config->dest_addr));
	if (sent == -1)
		print_error(MISC_ERROR, "");
}

int     receive_packet(t_ping *config, char *packet, int *recv)
{
	memset(packet, 0, 1024);
	struct sockaddr_in src_addr;
	socklen_t src_addr_len = sizeof(src_addr);
	*recv = recvfrom(config->sockfd, packet, 1024, 0, (struct sockaddr *)&src_addr, &src_addr_len);
	if (*recv == -1)
    {
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR)
            print_error(MISC_ERROR, strerror(errno));
        return (TIMEOUT);
    }
    return (0);
}

int     validate_packet(char *packet, int expected_seq)
{
	ft_iphdr *ip_hdr = (ft_iphdr *)packet;
	int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;
	ft_icmphdr *icmp_hdr = (ft_icmphdr *)(packet + ip_header_len);

	if (icmp_hdr->type != 0)
	{
		ft_iphdr *embedded_ip = (ft_iphdr *)(packet + ip_header_len + 8);
		int embedded_ip_len = (embedded_ip->version_ihl & 0x0F) * 4;
		ft_icmphdr *embedded_icmp = (ft_icmphdr *)(packet + ip_header_len + 8 + embedded_ip_len);

		if (ntohs(embedded_icmp->un.echo.id) != (getpid() & 0xFFFF)
			|| ntohs(embedded_icmp->un.echo.sequence) != expected_seq)
			return NOT_MINE;

		return ICMP_ERROR;
	}

	if (ntohs(icmp_hdr->un.echo.id) != (getpid() & 0xFFFF)
		|| ntohs(icmp_hdr->un.echo.sequence) != expected_seq)
		return NOT_MINE;

	return(VALID_REPLY);
}