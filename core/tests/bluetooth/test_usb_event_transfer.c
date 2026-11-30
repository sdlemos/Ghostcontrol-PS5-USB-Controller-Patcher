#include "hci_rx.h"
#include <assert.h>
#include <string.h>

int main(void)
{
    hci_rx rx;
    unsigned char event[HCI_EVENT_MAX] = {0x2f, 255};
    unsigned char received[HCI_PKT_MAX];
    int kind = 0;

    hci_rx_init(&rx);
    assert(hci_rx_read(&rx, HCI_PACKET_EVENT, event, sizeof event, 1, 1) == 1);
    assert(hci_rx_next(&rx, &kind, received, sizeof received) == sizeof event);
    assert(kind == HCI_PACKET_EVENT && !memcmp(event, received, sizeof event));

    /* An incomplete completion must never be stitched to a different read. */
    hci_rx_init(&rx);
    assert(hci_rx_read(&rx, HCI_PACKET_EVENT, event, 16, 1, 1) < 0);
    assert(!strcmp(rx.failure, "HCI event length does not match USB transfer"));
    assert(hci_rx_next(&rx, &kind, received, sizeof received) < 0);

    /* A short USB completion carrying a whole HCI event is valid. */
    const unsigned char inquiry_complete[] = {0x01, 1, 0};
    hci_rx_init(&rx);
    assert(hci_rx_read(&rx, HCI_PACKET_EVENT, NULL, 0, 1, 1) == 0);
    assert(hci_rx_read(&rx, HCI_PACKET_EVENT, inquiry_complete,
                       sizeof inquiry_complete, 1, 1) == 1);
    assert(hci_rx_next(&rx, &kind, received, sizeof received) == sizeof inquiry_complete);
    return 0;
}
