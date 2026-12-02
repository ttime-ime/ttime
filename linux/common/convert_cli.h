/* Headless convert CLI shared by ttime-ui and ttime-settings. */
#ifndef TTIME_CONVERT_CLI_H
#define TTIME_CONVERT_CLI_H

/* --convert [--to-tibetan|--to-wylie]. Returns an exit code when argv is a
 * convert invocation, or -1 when the caller should continue normally. */
int convert_run_cli(int argc, char **argv);

#endif
