#include <iostream>
#include <thread>
#include <csignal>
#include <cstring>   // memset
#include <cstdlib>   // exit
#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>

static volatile sig_atomic_t exit_indicator = 0;

void terminate(int signal)
{
  exit_indicator = 1;
}

int main(int argc, char **argv)
{
  // Setting up signals to catch TERM and INT signals.
  struct sigaction action;
  memset(&action, 0, sizeof(struct sigaction));
  action.sa_handler = terminate;
  sigaction(SIGTERM, &action, nullptr);
  sigaction(SIGINT, &action, nullptr);

  std::cout << "Starting DPDK program..." << std::endl;

  // Initailizing the DPDK EAL (Environment Abstraction Layer). This is the first step of a DPDK program before we call
  // any further DPDK API
  // The arguements passed to this programs are passed to the "rte_eal_init()" DPDK API. A user must pass DPDK EAL arguements
  // before the application arguements. The DPDK EAL arguements and application arguements must be separated by '--'.
  // For example: ./<dpdk_application> --lcores=0 -n 4 -- -s 1 -t 2. '--' will tell the rte_eal_init() that all the DPDK EAL
  // arguements are present before this.
  // In the above example the DPDK EAL arguements are --lcores and -n. The user arguements are -s and -t.
  // DPDK EAL arguement '--lcores=0' means that this DPDK application will use core 0 to run the main function (main thread).
  // A DPDK application sets the affinity of execution threads to specific logical cores to achieve performance.
  // DPDK EAL arguement '-n 4' means that this DPDK application uses 4 memory channels.

  int32_t return_val = rte_eal_init(argc, argv);
  if(return_val < 0)
  {
    std::cerr << "Unable to initialize DPDK EAL (Environment Abstraction Layer). Error code: " << rte_errno << std::endl;
    exit(1);
  }

  // rte_eal_init() DPDK API will return the number of EAL arguements processed. SO we will subtract the number of DPDK EAL
  // arguements from the total arguements and point argv to the first user arguement.
  // For example: ./<dpdk_application> --lcores=0 -n 4 -- -s 1 -t 2
  // rte_eal_init() will return 4. The total arguements passed to this program is 9. So after subtracting the actual user arguements
  // is (9 - 4 = 5). Setting 'argv' to point to the start of the user arguement which is '--'

  argc -= return_val;
  argv += return_val;

  uint16_t port_ids[RTE_MAX_ETHPORTS] = {0};
  int16_t id = 0;
  int16_t total_port_count = 0;

  // Detecting the available ports (ethernet interfaces) in the system.
  RTE_ETH_FOREACH_DEV(id)
  {
    port_ids[total_port_count] = id;
    total_port_count++;
    if(total_port_count >= RTE_MAX_ETHPORTS)
    {
      std::cerr << "Total number of detected ports exceeds RTE_MAX_ETHPORTS. " << std::endl;
      rte_eal_cleanup();
      exit(1);
    }
  }

  if(total_port_count == 0)
  {
    std::cerr << "No ports detected in the system. " << std::endl;
    rte_eal_cleanup();
    return 1;
  }

  std::cout << "Total ports detected: " << total_port_count << std::endl;

  // Creating memory pool which contains the memory buffers. A memory buffer is the buffer where DPDK driver will write an
  // incoming packet. Below memory pool has name "mempool_1" and has 1023 available memory buffer. A single memory buffer
  // has a size of RTE_MBUF_DEFAULT_BUF_SIZE (2048 Bytes + 128 Bytes).

  rte_mempool *memory_pool = rte_pktmbuf_pool_create("mempool_1", 1023, 512, 0, RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());

  // Configuring the port (ethernet interface). An ethernet interface can have multiple receive queues and transmit queues.
  // Currently we are setting up only one recieve queue and no transmit queue as we are not sending packets in this tutorial.

  const uint16_t rx_queues = 1;
  const uint16_t tx_queues = 0;

  rte_eth_conf portConf =
  {
    .rxmode = {.mq_mode = RTE_ETH_MQ_RX_NONE},
    .txmode = {.mq_mode = RTE_ETH_MQ_TX_NONE}
  };

  // Configure the port (ethernet interface).

  if((return_val = rte_eth_dev_configure(port_ids[0], rx_queues, tx_queues, &portConf)) != 0)
  {
    std::cerr << "Unable to configure port. port Id: " << port_ids[0] << " Return Code: " << return_val << std::endl;
    rte_eal_cleanup();
    exit(1);
  }

  const int16_t portSocketId = rte_eth_dev_socket_id(port_ids[0]);
  const int16_t coreSocketId = rte_socket_id();

  // Configure the queue(s) of the port.

  for(uint16_t i = 0; i < rx_queues; i++)
  {
    return_val = rte_eth_rx_queue_setup(port_ids[0], i, 256, ((portSocketId >= 0) ? portSocketId : coreSocketId), nullptr, memory_pool);

    if(return_val < 0)
    {
      std::cerr << "Unable to setup RX queue " << i << " Port Id: " << port_ids[0] << " Return Code: " << return_val << std::endl;
      rte_eal_cleanup();
      exit(1);
    }

    std::cout << "Port Id: " << port_ids[0] << " Rx Queue: " << i << " setup successful. Socket Id: " << ((portSocketId >= 0) ? portSocketId : coreSocketId) << std::endl;
  }

  // Enable promiscuous mode on the port. Not all the DPDK drivers provide the functionality to enable promiscuous mode. So we are going to
  // ignore the result if the API fails.

  return_val = rte_eth_promiscuous_enable(port_ids[0]);
  if(return_val < 0)
  {
    std::cout << "Warning: Unable to set up the promiscuous mode for port Id: " << port_ids[0] << " Return Code: " << return_val << " Ignoring..." << std::endl;
  }

  // All the configuration is done. Finally starting the port (ethernet interface) so that we can start recieving the packets.

  return_val = rte_eth_dev_start(port_ids[0]);
  if(return_val < 0)
  {
    std::cerr << "Unable to start port Id: " << port_ids[0] << std::endl;
    rte_eal_cleanup();
    exit(1);
  }

  std::cout << "Port configuration successful. Port Id: " << port_ids[0] << std::endl;
  std::cout << "Waiting for incoming packets on the ethernet port..." << std::endl;

  rte_mbuf* received_packets[32];
  uint16_t rx_packets = 0;

  // Now we go into a loop to continously check the port (ethernet interface) for any incoming packets. This process is called polling.
  while(!exit_indicator)
  {
    rx_packets = rte_eth_rx_burst(port_ids[0], 0, received_packets, 32);

    if(rx_packets == 0)
    {
      using namespace std::literals;
      std::this_thread::sleep_for(10us);
      continue;
    }

    for(uint16_t i = 0; i < rx_packets; i++)
    {
      std::cout << "Packet recieved. Length: " << received_packets[i]->pkt_len << std::endl;
    }

    // Free all the received packets.
    rte_pktmbuf_free_bulk(received_packets, rx_packets);
  }

  std::cout << "Exiting DPDK program..." << std::endl;
  rte_eal_cleanup();
  return 0;
}
