#include "ft_ping.h"

volatile sig_atomic_t g_running = 1;

void sigcatch(int sig)
{
	(void)sig;
	g_running = 0;
}

int	receival_loop(t_ping *config, char *packet, int sequence, int *recv_bytes)
{
	int packet_status;
	do
	{
		if (receive_packet(config, packet, recv_bytes) == TIMEOUT)
			return (TIMEOUT);
		packet_status = validate_packet(packet, sequence);
	}
	while (g_running && packet_status == NOT_MINE);
	return (packet_status);
}

int	main(int argc, char **argv)
{
	t_ping config;
	
	setup(&config, argc, argv);
	signal(SIGINT, sigcatch);
	print_header(&config);

	int sequence = 1;
	while (g_running)
	{
		char packet[1024];
		build_packet(packet, sequence);
		send_packet(&config, packet);
		
		int recv_bytes = 0;
		switch (receival_loop(&config, packet, sequence, &recv_bytes))
		{
			case VALID_REPLY:
			{
				print_response(&config, packet, sequence, recv_bytes);
				update_stats(&(config.stats), packet);
				break;
			}
			case ICMP_ERROR: print_verbose(&config, packet, recv_bytes); break;
			case TIMEOUT: break;
		}
		sequence++;
		sleep(1);
	}
	print_stats(&config, sequence - 1);
	return (0);
}
