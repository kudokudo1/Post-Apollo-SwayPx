#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "sway/commands.h"
#include "sway/config.h"

static struct cmd_results *set_cursor_theme(int argc, char **argv, bool reset_default) {
	struct cmd_results *error = NULL;
	if ((error = checkarg(argc, "xcursor_theme", EXPECTED_AT_LEAST, 1)) ||
		(error = checkarg(argc, "xcursor_theme", EXPECTED_AT_MOST, 2))) {
		return error;
	}
	if (!config->handler_context.seat_config) {
		return cmd_results_new(CMD_FAILURE, "No seat defined");
	}

	const char *theme_name = argv[0];

	unsigned size = 24;

	if (argc == 2) {
		char *end;
		errno = 0;
		unsigned long parsed = strtoul(argv[1], &end, 10);
		if (errno || end == argv[1] || *end || parsed < 1 || parsed > (reset_default ? 512UL : (unsigned long)INT_MAX)) {
			return cmd_results_new(
				CMD_INVALID, reset_default ? "Expected a cursor size from 1 to 512" :
				"Expected a positive integer size");
		}
		size = parsed;
	}

	char *name = reset_default ? NULL : strdup(theme_name);
	if (!reset_default && !name) {
		return cmd_results_new(CMD_FAILURE, "Unable to allocate cursor theme");
	}
	free(config->handler_context.seat_config->xcursor_theme.name);
	config->handler_context.seat_config->xcursor_theme.name = name;
	config->handler_context.seat_config->xcursor_theme.explicitly_set = true;
	config->handler_context.seat_config->xcursor_theme.size = size;

	return cmd_results_new(CMD_SUCCESS, NULL);
}

struct cmd_results *seat_cmd_xcursor_theme(int argc, char **argv) {
	return set_cursor_theme(argc, argv, false);
}

struct cmd_results *seat_cmd_xcursor_theme_reset(int argc, char **argv) {
	struct cmd_results *error = checkarg(argc, "xcursor_theme_reset", EXPECTED_AT_MOST, 1);
	if (error) {
		return error;
	}
	char *args[] = { "default", argc == 1 ? argv[0] : "24" };
	return set_cursor_theme(2, args, true);
}
