#include "ft_ping.h"

double get_rtt_from_packet(char *packet)
{
	ft_iphdr *ip_hdr = (ft_iphdr *)packet;
	int ip_header_len = (ip_hdr->version_ihl & 0x0F) * 4;

	struct timeval sent_tv, now_tv;
	memcpy(&sent_tv, packet + ip_header_len + 8, sizeof(sent_tv));
	gettimeofday(&now_tv, NULL);
	long sec = now_tv.tv_sec - sent_tv.tv_sec;
	long usec = now_tv.tv_usec - sent_tv.tv_usec;
	if (usec < 0)
	{
		sec -= 1;
		usec += 1000000;
	}
	return (sec * 1000.0 + usec / 1000.0);
}

void update_stats(t_stats *stats, char *packet)
{
	double rtt = get_rtt_from_packet(packet);
    stats->rcv_packets++;
    stats->rtt_sum += rtt;
    stats->rtt_sum_sq += rtt * rtt;
    if (rtt < stats->rtt_min)
        stats->rtt_min = rtt;
    if (rtt > stats->rtt_max)
        stats->rtt_max = rtt;
}