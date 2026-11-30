#include <stddef.h>
#include "board.h"
#include "app.h"
#include "app_tcp.h"

int main(void) { board_run(APP_SERVER_OCTET, NULL, server_update); }
