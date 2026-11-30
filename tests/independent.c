#define main original_main
#include "test_tcp.c"
#undef main
int main(int argc, char **argv)
{
    CHECK(argc == 2);
    if (!strcmp(argv[1], "retry-fin")) {
        uint8_t a[] = {0x54,1,0,0,0,0}, b[] = {0x54,1,255,255,255,255};
        uint8_t expected[] = {0x54,0x81,0,0,0,0,0x54,0x81,255,255,255,255};
        accept_inbound();
        struct pbuf p = packet(a,6,NULL), q = packet(b,6,NULL);
        CHECK(receive(&inbound,&p) == ERR_OK);
        write_error = ERR_MEM;
        server_update(true);
        CHECK(receive(&inbound,&q) == ERR_MEM && frees == 0);
        write_error = ERR_OK;
        server_update(true);
        CHECK(receive(&inbound,&q) == ERR_OK);
        CHECK(receive(&inbound,NULL) == ERR_OK);
        server_update(true);
        CHECK(written == 12 && !memcmp(wire,expected,12));
        CHECK(server_accepted == 2 && frees == 2 && recved == 12 && closes == 1);
    } else if (!strcmp(argv[1], "blocked-expiry")) {
        uint8_t a[] = {0x54,1,0,0,0,7};
        accept_inbound();
        struct pbuf p = packet(a,6,NULL);
        CHECK(receive(&inbound,&p) == ERR_OK);
        output_error = ERR_MEM;
        server_update(true);
        CHECK(writes == 1 && frees == 0);
        now += APP_SERVER_IDLE_MS;
        server_update(true);
        CHECK(aborts == 1 && frees == 1 && writes == 1);
        CHECK(accept_fn(NULL,&other,ERR_OK) == ERR_OK);
        output_error = ERR_OK;
        CHECK(receive(&other,&p) == ERR_OK);
        server_update(true);
        CHECK(writes == 2 && server_accepted == 2 && frees == 2);
    } else if (!strcmp(argv[1], "wrap-invalid")) {
        client_sequence = UINT32_MAX;
        client_init(false);
        press(true);
        connected();
        uint8_t expected[] = {0x54,1,0,0,0,0};
        CHECK(client_sequence == 0 && !memcmp(wire,expected,6));
        uint8_t invalid[] = {0x54,1,0,0,0,0};
        struct pbuf tail = packet(invalid+2,4,NULL), head = packet(invalid,2,&tail);
        CHECK(receive(outbound,&head) == ERR_ABRT);
        CHECK(client_result == CLIENT_PROTOCOL_ERROR && aborts == 1 && frees == 1);
        press(true);
        connected();
        uint8_t valid[] = {0x54,0x81,0,0,0,1};
        struct pbuf reply = packet(valid,6,NULL);
        CHECK(receive(outbound,&reply) == ERR_OK);
        sample(false,true,0);
        CHECK(client_result == CLIENT_ACCEPTED && aborts == 2);
    } else return 2;
    printf("PASS %s\n",argv[1]);
    return 0;
}
