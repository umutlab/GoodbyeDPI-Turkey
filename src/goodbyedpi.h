#define HOST_MAXLEN 253    // Maximum length of a hostname according to DNS standards
// Maximum packet size to process: WinDivert's WINDIVERT_MTU_MAX (40 + 0xFFFF).
// With offloading, packets can be far larger than the 9016-byte jumbo MTU,
// and WinDivertRecv fails on anything that does not fit.
#define MAX_PACKET_SIZE (40 + 0xFFFF)

#ifndef DEBUG
#define debug(...) do {} while (0)    // No-op debug function when not in debug mode
#else
#define debug(...) printf(__VA_ARGS__)    // Print debug messages when in debug mode
#endif

int main(int argc, char *argv[]);    // Main program entry point
void deinit_all();    // Clean up and free all resources before exiting
void request_stop(void);    // Ask the packet loop to stop (signal and service safe)
