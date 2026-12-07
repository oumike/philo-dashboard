# SPDX-License-Identifier: GPL-3.0-or-later
# From rhino-moshi (scripts/patch_libssh_oom.py).
#
# Stops LibSSH-ESP32 leaving a channel poisoned when the heap runs out.
#
# When appending received data to a channel's buffer fails for lack of memory,
# channel_default_bufferize() frees the buffer, sets it to NULL and carries on
# with the channel open. The next ssh_channel_poll() or read on that channel
# dereferences the NULL (a load access fault at 0x4), or, if the free happened
# inside the poll, a dangling pointer. On a small heap a big backlog
# arriving while the heap is low does exactly that.
#
# Patched: the buffer is kept and the channel marked at EOF. Whatever was
# already buffered can still be read, then poll() reports SSH_EOF and the
# WebSocket client closes the channel cleanly, instead of crashing the device.
#
# Idempotent, and safe to run before libdeps exist: on a fresh checkout the
# first build may run this before LibSSH-ESP32 is downloaded, in which case it
# warns and the patch lands on the next build. If you see that warning, build
# once more.
Import("env")
import os

MARKER = "philo-oom-patch"

path = os.path.join(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"),
                    "LibSSH-ESP32", "src", "channels.c")


def fixed(stream):
    return ("""    if (ssh_buffer_add_data(channel->%s_buffer, data, len) < 0) {
      ssh_set_error_oom(session);
      SSH_BUFFER_FREE(channel->%s_buffer);
      channel->%s_buffer = NULL;
      return -1;
    }""" % (stream, stream, stream),
            """    if (ssh_buffer_add_data(channel->%s_buffer, data, len) < 0) {
      ssh_set_error_oom(session);
      /* %s: keep the buffer (freeing it left a NULL for the next
       * poll or read to dereference) and end the channel: the data is lost. */
      channel->remote_eof = 1;
      return -1;
    }""" % (stream, MARKER))


if not os.path.isfile(path):
    print("[patch_libssh_oom] LibSSH-ESP32 not fetched yet: %s" % path)
    print("[patch_libssh_oom] NOT patched - run the build once more")
else:
    with open(path) as f:
        src = f.read()
    if MARKER in src:
        print("[patch_libssh_oom] already patched")
    else:
        pairs = [fixed("stdout"), fixed("stderr")]
        if all(old in src for old, _ in pairs):
            for old, new in pairs:
                src = src.replace(old, new, 1)
            with open(path, "w") as f:
                f.write(src)
            print("[patch_libssh_oom] patched channel_default_bufferize() OOM handling")
        else:
            # Better a build that can still crash on OOM than one that silently
            # claims a patch that did not land.
            print("[patch_libssh_oom] WARNING: pattern not found - LibSSH-ESP32 version drift?")
            print("[patch_libssh_oom] WARNING: check channel_default_bufferize() by hand, NOT patched")
