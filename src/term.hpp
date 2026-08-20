#pragma once

// WebSocket PTY bridge for machinectl shell. Listens on
// $ONEKVM_EXTENSION_SOCKET/term.sock.
int RunTerm();
