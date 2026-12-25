package airplay

import (
	"context"
	"io"
	"net"
	"time"
)

type PCMBlock struct {
	Samples []byte
	PTS     time.Time
}

type feedVideo struct {
	ctx   context.Context
	units <-chan VideoAccessUnit
}

func (f feedVideo) ReadVideoAccessUnit() (VideoAccessUnit, error) {
	select {
	case unit := <-f.units:
		return unit, nil
	case <-f.ctx.Done():
		return VideoAccessUnit{}, io.EOF
	}
}

func NewVideoFeed(ctx context.Context, units <-chan VideoAccessUnit) *ScreenCapture {
	ctx, cancel := context.WithCancel(ctx)
	return &ScreenCapture{frames: feedVideo{ctx, units}, cancel: cancel, waitCh: make(chan struct{}), streamOnly: true}
}

func NewAudioFeed(ctx context.Context, codec AudioCodec, blocks <-chan PCMBlock) (*AudioCapture, error) {
	ctx, cancel := context.WithCancel(ctx)
	capture := &AudioCapture{codec: codec, cancel: cancel, waitCh: make(chan struct{})}
	capture.pcmFrames = &nativePCMFrames{read: func() (nativePCMBlock, error) {
		select {
		case block := <-blocks:
			return nativePCMBlock{samples: block.Samples, pts: block.PTS}, nil
		case <-ctx.Done():
			return nativePCMBlock{}, io.EOF
		}
	}}
	if codec == AudioCodecAACELD {
		var err error
		if capture.eld, err = newELDEncoder(); err != nil {
			cancel()
			return nil, err
		}
	} else {
		capture.alac = &alacEncoder{}
	}
	context.AfterFunc(ctx, func() { close(capture.waitCh) })
	return capture, nil
}

func DeviceFromTXT(name, host string, port int, txt map[string]string) AirPlayDevice {
	device := AirPlayDevice{Name: name, IP: host, Port: port}
	populateDeviceFromTXT(&device, txt)
	return device
}

func (c *AirPlayClient) LocalAddr() net.Addr { return c.conn.LocalAddr() }

func (c *AirPlayClient) NewCredentials() *SavedCredentials {
	receiver := c.ReceiverIdentity()
	if c.PairKeys == nil || receiver == nil || c.PairingProtocol() != PairingProtocolHAP {
		return nil
	}
	return &SavedCredentials{
		PairingID: c.PairingID, Ed25519Public: c.PairKeys.Ed25519Public, Ed25519Seed: c.PairKeys.Ed25519Private.Seed(),
		PairingProtocol: PairingProtocolHAP, ReceiverID: receiver.ID, ReceiverPublicKey: receiver.PublicKey,
	}
}
