#ifndef VNDEGEN_RCLONE_H
#define VNDEGEN_RCLONE_H

// rclone's remote control API, built into VNDegen. See rclone.go.

/// Starts rclone with an in-memory config. Call once before any other function.
void VNDRcloneInitialize(void);

/// Starts the call named `call`: VNDRcloneCancel can cancel it from now on. Each VNDRcloneBegin needs one VNDRcloneCall.
void VNDRcloneBegin(long long call);

/// Runs the rc method `method` with the JSON object `input` and returns its JSON reply, which the caller frees with
/// VNDRcloneFree. `*status` is an HTTP status: 200 on success. Blocks until the method ends. `call` is a name given to
/// VNDRcloneBegin first.
char *VNDRcloneCall(long long call, const char *method, const char *input, int *status);

/// Cancels the call named `call` between its VNDRcloneBegin and the end of its VNDRcloneCall. Does nothing otherwise.
void VNDRcloneCancel(long long call);

void VNDRcloneFree(char *string);

/// One step of the AirPlay session named `session`, as JSON in and out. The caller frees the reply with VNDRcloneFree.
/// Blocks until the step ends. See airplay.go.
char *VNDAirPlay(long long session, const char *input);

/// Ends the session, and with it a step that is still running.
void VNDAirPlayStop(long long session);

#endif
