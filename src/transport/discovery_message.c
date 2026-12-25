#include "discovery_message.h"

#include <string.h>

// Raise this when the layout below or a message in pairing.c changes. Other versions are then
// ignored.
#define VERSION 2

static const char MAGIC[9] = {'P', 'A', 'T', 'C', 'H', 'C', 'O', 'R', 'D'};

// Where each part of the message starts. The name fills the rest.
enum {
    VERSION_AT = sizeof MAGIC,
    KIND_AT = VERSION_AT + 1,
    ID_AT = KIND_AT + 1,
    NAME_AT = ID_AT + sizeof(uint64_t),
};

// Writes a number as 8 bytes, the biggest part first, so every computer reads it the same.
static void write_u64(unsigned char *out, uint64_t value)
{
    for (size_t i = sizeof value; i > 0; i--) {
        out[i - 1] = (unsigned char)(value & 0xFF);
        value >>= 8;
    }
}

// Reads the 8 bytes that write_u64 wrote.
static uint64_t read_u64(const unsigned char *bytes)
{
    uint64_t value = 0;
    for (int i = 0; i < 8; i++) {
        value = value << 8 | bytes[i];
    }
    return value;
}

// Copies a name and replaces everything but plain letters and signs: "a\nb" gives "a?b".
static void copy_clean_name(char *out, const unsigned char *name, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        bool plain = name[i] >= ' ' && name[i] <= '~';
        out[i] = plain ? (char)name[i] : '?';
    }
    out[length] = '\0';
}

bool discovery_message_write(NetDatagram *out, const DiscoveryMessage *message)
{
    if (message->address_owner != DISCOVERY_RECEIVER) {
        return false;
    }
    size_t name_length = strlen(message->device.name);
    out->address = message->device.address;
    out->size = NAME_AT + name_length;
    memcpy(out->data, MAGIC, sizeof MAGIC);
    out->data[VERSION_AT] = VERSION;
    out->data[KIND_AT] = (unsigned char)message->kind;
    write_u64(out->data + ID_AT, message->device.id);
    memcpy(out->data + NAME_AT, message->device.name, name_length);
    return true;
}

// Tells whether the bytes before the name are from this version of Patchcord.
static bool is_discovery_message(const NetDatagram *datagram)
{
    return datagram->size > NAME_AT && datagram->size < NAME_AT + DEVICE_NAME_SIZE &&
           memcmp(datagram->data, MAGIC, sizeof MAGIC) == 0 &&
           datagram->data[VERSION_AT] == VERSION && datagram->data[KIND_AT] >= DISCOVERY_ASK &&
           datagram->data[KIND_AT] <= DISCOVERY_BYE;
}

bool discovery_message_read(DiscoveryMessage *out, const NetDatagram *datagram)
{
    if (!is_discovery_message(datagram)) {
        return false;
    }
    out->kind = (DiscoveryMessageKind)datagram->data[KIND_AT];
    out->address_owner = DISCOVERY_SENDER;
    out->device.id = read_u64(datagram->data + ID_AT);
    out->device.address = datagram->address;
    copy_clean_name(out->device.name, datagram->data + NAME_AT, datagram->size - NAME_AT);
    return true;
}
