CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c99

.PHONY: all clean

all: task31_server task31_client

task31_server: task31_server.c
	@LIBS=""; [ "`uname -s`" = "SunOS" ] && LIBS="-lsocket -lnsl"; \
	$(CC) $(CFLAGS) task31_server.c -o task31_server $$LIBS

task31_client: task31_client.c
	@LIBS=""; [ "`uname -s`" = "SunOS" ] && LIBS="-lsocket -lnsl"; \
	$(CC) $(CFLAGS) task31_client.c -o task31_client $$LIBS


CLIENT_CHARS = 1024

test:
	@{ printf '%*s' $(CLIENT_CHARS) '' | tr ' ' 'A'; printf '\n'; } | ./task31_client >/dev/null & \
	{ printf '%*s' $(CLIENT_CHARS) '' | tr ' ' 'B'; printf '\n'; } | ./task31_client >/dev/null & \
	wait
clean:
	rm -f task31_server task31_client /tmp/task31_vkhokhlova.sock

