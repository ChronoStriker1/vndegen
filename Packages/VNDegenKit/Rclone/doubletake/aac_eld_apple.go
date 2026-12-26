package airplay

/*
#cgo LDFLAGS: -framework AudioToolbox -framework CoreFoundation
#include <AudioToolbox/AudioToolbox.h>

typedef struct { const void *data; UInt32 size; } vnd_pcm;

static OSStatus vnd_eld_open(AudioConverterRef *converter) {
	AudioStreamBasicDescription in = {44100, kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 4, 1, 4, 2, 16, 0};
	AudioStreamBasicDescription out = {44100, kAudioFormatMPEG4AAC_ELD, 0, 0, 480, 0, 2, 0, 0};
	OSStatus status = AudioConverterNew(&in, &out, converter);
	if (status) return status;
	UInt32 rate = 128000;
	AudioConverterSetProperty(*converter, kAudioConverterEncodeBitRate, sizeof rate, &rate);
	UInt32 size = sizeof out;
	status = AudioConverterGetProperty(*converter, kAudioConverterCurrentOutputStreamDescription, &size, &out);
	if (!status && out.mFramesPerPacket != 480) status = kAudioConverterErr_FormatNotSupported;
	if (status) { AudioConverterDispose(*converter); *converter = NULL; }
	return status;
}

static OSStatus vnd_eld_input(AudioConverterRef converter, UInt32 *packets, AudioBufferList *data, AudioStreamPacketDescription **descriptions, void *context) {
	vnd_pcm *pcm = context;
	if (!pcm->size) { *packets = 0; return 'more'; }
	data->mBuffers[0].mNumberChannels = 2;
	data->mBuffers[0].mData = (void *)pcm->data;
	data->mBuffers[0].mDataByteSize = pcm->size;
	*packets = pcm->size / 4;
	pcm->size = 0;
	return noErr;
}

static OSStatus vnd_eld_encode(AudioConverterRef converter, const void *data, UInt32 size, void *out, UInt32 *written) {
	vnd_pcm pcm = {data, size};
	AudioBufferList list = {1, {{2, *written, out}}};
	AudioStreamPacketDescription description;
	UInt32 packets = 1;
	OSStatus status = AudioConverterFillComplexBuffer(converter, vnd_eld_input, &pcm, &packets, &list, &description);
	*written = packets ? description.mDataByteSize : 0;
	return status == 'more' ? noErr : status;
}
*/
import "C"

import (
	"fmt"
	"unsafe"
)

var aacELDEncoderAvailable = true

type eldEncoder struct{ converter C.AudioConverterRef }

func newELDEncoder() (*eldEncoder, error) {
	encoder := &eldEncoder{}
	if status := C.vnd_eld_open(&encoder.converter); status != 0 {
		return nil, fmt.Errorf("%w: AudioConverter error %d", ErrAACELDUnavailable, int(status))
	}
	return encoder, nil
}

func (e *eldEncoder) Encode(pcm, out []byte) (int, error) {
	if len(pcm) == 0 || len(out) == 0 {
		return 0, fmt.Errorf("AAC-ELD needs samples and room for its output")
	}
	written := C.UInt32(len(out))
	if status := C.vnd_eld_encode(e.converter, unsafe.Pointer(&pcm[0]), C.UInt32(len(pcm)), unsafe.Pointer(&out[0]), &written); status != 0 {
		return 0, fmt.Errorf("encode AAC-ELD: AudioConverter error %d", int(status))
	}
	return int(written), nil
}

func (e *eldEncoder) Close() {
	if e.converter != nil {
		C.AudioConverterDispose(e.converter)
		e.converter = nil
	}
}
