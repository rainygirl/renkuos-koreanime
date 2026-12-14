/*
 * Copyright 2026 rainygirl. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * keyinj -- types keys through the KeyInject device (KeyInject.cpp), for
 * the end-to-end tests.
 *
 *   keyinj [-d <ms>] <tokens>...      press the keys, <ms> apart (150)
 *   keyinj -w <seconds>               wait for the device's port
 *
 * Each argument holds one or more tokens separated by spaces, so
 * `keyinj "d j s d j f9 1"` and `keyinj d j s d j f9 1` are the same.
 * Tokens: a-z, 0-9, spc, S-spc (Shift+Space), f9, bs, ret, esc, up, down.
 * The letters are those of the US keyboard: Korean comes out of them as on
 * a 2-beolsik keyboard when the input method is in Korean mode.
 *
 * Plain C++98, for gcc2.
 */

#include <InterfaceDefs.h>
#include <OS.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const char* const kPortName = "koreanime-keyinject";


struct Key {
	int32	code;
	uint32	modifiers;
	char	bytes[4];
};


static bool
key_for(const char* token, Key* key)
{
	static const char* const kRows[3] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" };
	static const int32 kRowStart[3] = { 0x27, 0x3c, 0x4c };

	memset(key, 0, sizeof(Key));
	key->code = -1;
	if (strlen(token) == 1 && token[0] >= 'a' && token[0] <= 'z') {
		for (int row = 0; row < 3; row++) {
			const char* at = strchr(kRows[row], token[0]);
			if (at != NULL)
				key->code = kRowStart[row] + (int32)(at - kRows[row]);
		}
		key->bytes[0] = token[0];
	} else if (strlen(token) == 1 && token[0] >= '1' && token[0] <= '9') {
		key->code = 0x12 + (token[0] - '1');
		key->bytes[0] = token[0];
	} else if (strcmp(token, "0") == 0) {
		key->code = 0x1b;
		key->bytes[0] = '0';
	} else if (strcmp(token, "spc") == 0) {
		key->code = 0x5e;
		key->bytes[0] = ' ';
	} else if (strcmp(token, "S-spc") == 0) {
		key->code = 0x5e;
		key->bytes[0] = ' ';
		key->modifiers = B_SHIFT_KEY | B_LEFT_SHIFT_KEY;
	} else if (strcmp(token, "f9") == 0) {
		key->code = B_F9_KEY;
		key->bytes[0] = B_FUNCTION_KEY;
	} else if (strcmp(token, "bs") == 0) {
		key->code = 0x1e;
		key->bytes[0] = B_BACKSPACE;
	} else if (strcmp(token, "ret") == 0) {
		key->code = 0x47;
		key->bytes[0] = B_ENTER;
	} else if (strcmp(token, "esc") == 0) {
		key->code = 0x01;
		key->bytes[0] = B_ESCAPE;
	} else if (strcmp(token, "up") == 0) {
		key->code = 0x57;
		key->bytes[0] = B_UP_ARROW;
	} else if (strcmp(token, "down") == 0) {
		key->code = 0x62;
		key->bytes[0] = B_DOWN_ARROW;
	}
	return key->code >= 0;
}


static int
usage(const char* name)
{
	fprintf(stderr, "usage: %s [-d <ms>] <tokens>...\n"
		"       %s -w <seconds>\n"
		"tokens: a-z 0-9 spc S-spc f9 bs ret esc up down\n", name, name);
	return 1;
}


int
main(int argc, char** argv)
{
	bigtime_t delay = 150000;
	int first = 1;
	if (argc > 2 && strcmp(argv[1], "-w") == 0) {
		int seconds = atoi(argv[2]);
		for (int i = 0; i <= seconds * 10; i++) {
			if (find_port(kPortName) >= 0)
				return 0;
			snooze(100000);
		}
		fprintf(stderr, "keyinj: no %s port\n", kPortName);
		return 1;
	}
	if (argc > 2 && strcmp(argv[1], "-d") == 0) {
		delay = atoi(argv[2]) * (bigtime_t)1000;
		first = 3;
	}
	if (first >= argc)
		return usage(argv[0]);

	port_id port = find_port(kPortName);
	if (port < 0) {
		fprintf(stderr, "keyinj: no %s port (is KeyInject installed?)\n",
			kPortName);
		return 1;
	}

	// check every token before typing any
	for (int pass = 0; pass < 2; pass++) {
		for (int i = first; i < argc; i++) {
			char tokens[256];
			strncpy(tokens, argv[i], sizeof(tokens) - 1);
			tokens[sizeof(tokens) - 1] = '\0';
			char* save = NULL;
			for (char* token = strtok_r(tokens, " \t", &save); token != NULL;
					token = strtok_r(NULL, " \t", &save)) {
				Key key;
				if (!key_for(token, &key)) {
					fprintf(stderr, "keyinj: unknown key %s\n", token);
					return usage(argv[0]);
				}
				if (pass == 0)
					continue;
				char buffer[4 + sizeof(key.bytes)];
				size_t length = strlen(key.bytes);
				memcpy(buffer, &key.modifiers, 4);
				memcpy(buffer + 4, key.bytes, length);
				if (write_port(port, key.code, buffer, 4 + length) != B_OK) {
					fprintf(stderr, "keyinj: the port went away\n");
					return 1;
				}
				snooze(delay);
			}
		}
	}
	return 0;
}
