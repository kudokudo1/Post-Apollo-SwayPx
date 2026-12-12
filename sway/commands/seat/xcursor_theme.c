#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "sway/commands.h"
#include "sway/config.h"

struct cmd_results *seat_cmd_xcursor_theme(int argc, char **argv) {
	struct cmd_results *error = NULL;
	if ((error = checkarg(argc, "xcursor_theme", EXPECTED_AT_LEAST, 1)) ||
		(error = checkarg(argc, "xcursor_theme", EXPECTED_AT_MOST, 2))) {
		return error;
	}
	if (!config->handler_context.seat_config) {
		return cmd_results_new(CMD_FAILURE, "No seat defined");
	}

	const char *theme_name = argv[0];
	bool reset_default = strcmp(theme_name, "--reset-default") == 0;
	unsigned size = 24;

	if (argc == 2) {
		char *end;
		errno = 0;
		unsigned long parsed = strtoul(argv[1], &end, 10);
		if (errno || end == argv[1] || *end || parsed < 1 || parsed > 512) {
			return cmd_results_new(
				CMD_INVALID, "Expected a cursor size from 1 to 512");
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
