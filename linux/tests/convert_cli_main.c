/* Test driver: runs the shared --convert CLI (linux/common/convert_cli.c) without GTK. */
#include "convert_cli.h"

int main(int argc, char **argv) {
    const int rc = convert_run_cli(argc, argv);
    return rc < 0 ? 64 : rc;
}
