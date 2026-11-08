#pragma once

// WebSocket PTY bridge for a selected container interpreter. Listens on
// $ONEKVM_EXTENSION_SOCKET/term.sock.
int RunTerm();
