package main

/*
#include <stdlib.h>
*/
import "C"

import (
	"context"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"math"
	"net"
	"net/http"
	"strings"
	"sync"
	"syscall"
	"time"

	"doubletake/airplay"

	"golang.org/x/net/websocket"
)

type airPlayRequest struct {
	Action     string                    `json:"action"`
	Name       string                    `json:"name"`
	Host       string                    `json:"host"`
	Port       int                       `json:"port"`
	TXT        map[string]string         `json:"txt"`
	Saved      *airplay.SavedCredentials `json:"saved"`
	Code       string                    `json:"code"`
	LeadMillis int                       `json:"lead"`
}

type airPlayReply struct {
	State   string                    `json:"state"`
	Error   string                    `json:"error,omitempty"`
	Detail  string                    `json:"detail,omitempty"`
	URL     string                    `json:"url,omitempty"`
	Clock   string                    `json:"clock,omitempty"`
	Codec   string                    `json:"codec,omitempty"`
	Lead    int                       `json:"lead,omitempty"`
	Pairing *airplay.SavedCredentials `json:"pairing,omitempty"`
}

type airPlaySession struct {
	ctx      context.Context
	cancel   context.CancelFunc
	request  airPlayRequest
	client   *airplay.AirPlayClient
	info     *airplay.ReceiverInfo
	password bool
	lead     time.Duration
	video    chan airplay.VideoAccessUnit
	audio    chan airplay.PCMBlock
	ended    chan error
}

var (
	airPlayLock     sync.Mutex
	airPlaySessions = map[int64]*airPlaySession{}
)

//export VNDAirPlay
func VNDAirPlay(id C.longlong, input *C.char) *C.char {
	var request airPlayRequest
	reply := airPlayReply{State: "failed"}
	if err := json.Unmarshal([]byte(C.GoString(input)), &request); err != nil {
		reply.Error = err.Error()
	} else {
		airPlayLock.Lock()
		session := airPlaySessions[int64(id)]
		if session == nil && request.Action == "connect" {
			session = newAirPlaySession(request)
			airPlaySessions[int64(id)] = session
		}
		airPlayLock.Unlock()
		if session == nil {
			reply.State = "ended"
		} else if reply = session.run(request); reply.State == "failed" || reply.State == "ended" {
			VNDAirPlayStop(id)
		}
	}
	data, _ := json.Marshal(reply)
	return C.CString(string(data))
}

//export VNDAirPlayStop
func VNDAirPlayStop(id C.longlong) {
	airPlayLock.Lock()
	session := airPlaySessions[int64(id)]
	delete(airPlaySessions, int64(id))
	airPlayLock.Unlock()
	if session != nil {
		session.cancel()
	}
}

func newAirPlaySession(request airPlayRequest) *airPlaySession {
	ctx, cancel := context.WithCancel(context.Background())
	session := &airPlaySession{
		ctx: ctx, cancel: cancel, request: request, lead: time.Duration(request.LeadMillis) * time.Millisecond,
		video: make(chan airplay.VideoAccessUnit), audio: make(chan airplay.PCMBlock, 32), ended: make(chan error, 1),
	}
	return session
}

func (s *airPlaySession) run(request airPlayRequest) (reply airPlayReply) {
	var err error
	switch request.Action {
	case "connect":
		reply, err = s.connect()
	case "code":
		reply, err = s.enter(strings.TrimSpace(request.Code))
	case "wait":
		select {
		case err = <-s.ended:
		case <-s.ctx.Done():
		}
		reply.State = "ended"
	default:
		err = errors.New("unknown action")
	}
	if s.ctx.Err() != nil {
		return airPlayReply{State: "ended"}
	}
	if err != nil {
		return airPlayReply{State: "failed", Error: explain(request.Action, err), Detail: err.Error()}
	}
	return reply
}

func explain(action string, err error) string {
	var status *airplay.HTTPStatusError
	var network net.Error
	switch {
	case errors.As(err, &status) && status.StatusCode == http.StatusForbidden:
		return "It refused the connection. Check who can use AirPlay in its settings."
	case errors.Is(err, io.EOF), errors.Is(err, syscall.ECONNRESET), errors.Is(err, syscall.EPIPE), errors.As(err, &network):
		return "It stopped answering."
	case action == "code":
		return "It didn't accept the code or password."
	}
	return "VNDegen couldn't start the stream."
}

func (s *airPlaySession) dial() error {
	if s.client != nil {
		_ = s.client.Close()
	}
	device := airplay.DeviceFromTXT(s.request.Name, s.request.Host, s.request.Port, s.request.TXT)
	s.client = airplay.NewAirPlayClientForDevice(device)
	if err := s.client.Connect(s.ctx); err != nil {
		return err
	}
	client := s.client
	context.AfterFunc(s.ctx, func() {
		time.AfterFunc(2*time.Second, func() { _ = client.Close() })
	})
	var err error
	s.info, err = s.client.GetInfo()
	return err
}

func (s *airPlaySession) connect() (airPlayReply, error) {
	if err := s.dial(); err != nil {
		return airPlayReply{}, err
	}
	if s.info.RequiresPassword() {
		return s.ask(true)
	}
	if saved := s.request.Saved; saved.HasPairingCredentials() {
		verified := airplay.AfterSavedPairing(saved, func() error {
			if err := s.client.RestorePairingCredentials(saved); err != nil {
				return err
			}
			return s.client.PairVerify(s.ctx)
		}) == airplay.SavedPairingVerified
		if verified {
			return s.start()
		}
		if err := s.dial(); err != nil {
			return airPlayReply{}, err
		}
		return s.ask(false)
	}
	if s.info.RequiredPairingCredential() != airplay.PairingCredentialNone {
		return s.ask(false)
	}
	if err := s.client.Pair(s.ctx, ""); err == nil {
		reply, err := s.start()
		var status *airplay.HTTPStatusError
		if !errors.As(err, &status) {
			return reply, err
		}
	}
	if err := s.dial(); err != nil {
		return airPlayReply{}, err
	}
	return s.ask(false)
}

func (s *airPlaySession) ask(password bool) (airPlayReply, error) {
	s.password = password
	if password {
		return airPlayReply{State: "password"}, nil
	}
	return airPlayReply{State: "code"}, s.client.StartPINDisplay()
}

func (s *airPlaySession) enter(code string) (airPlayReply, error) {
	if !s.password {
		if err := s.client.PairWithCode(s.ctx, code); err != nil {
			return airPlayReply{}, err
		}
		return s.start()
	}
	if err := s.client.Pair(s.ctx, code); err != nil {
		if err := s.dial(); err != nil {
			return airPlayReply{}, err
		}
		s.client.SetPassword(code)
		if err := s.client.PairWithCode(s.ctx, code); err != nil {
			return airPlayReply{}, err
		}
	}
	return s.start()
}

func (s *airPlaySession) start() (airPlayReply, error) {
	if s.client.FpEkey == nil {
		if err := s.client.FairPlaySetup(s.ctx); err != nil && !errors.Is(err, airplay.ErrFairPlayUnsupported) {
			return airPlayReply{}, err
		}
	}
	mirror, err := s.client.SetupMirror(s.ctx, airplay.StreamConfig{
		FPS: 60, TargetWidth: 1920, TargetHeight: 1080, PreferredAudioCodec: airplay.AudioCodecALAC, PlayoutLatency: s.lead,
	})
	if errors.Is(err, airplay.ErrCredentialsRequired) && !s.password {
		return s.ask(true)
	}
	if err != nil {
		return airPlayReply{}, err
	}
	context.AfterFunc(s.ctx, func() { _ = mirror.Close() })
	reply := airPlayReply{State: "ready", Pairing: s.client.NewCredentials()}
	if mirror.HasAudio() {
		sound, err := airplay.NewAudioFeed(s.ctx, mirror.AudioCodec(), s.audio)
		if err != nil {
			return airPlayReply{}, err
		}
		reply.Codec = map[airplay.AudioCodec]string{airplay.AudioCodecALAC: "alac", airplay.AudioCodecAACELD: "aac-eld"}[mirror.AudioCodec()]
		go func() { s.end(mirror.StreamAudio(s.ctx, sound, mirror.AudioStream())) }()
	}
	go func() { s.end(mirror.StreamFrames(s.ctx, airplay.NewVideoFeed(s.ctx, s.video), 0)) }()
	var lead time.Duration
	reply.Clock, lead, _ = mirror.PlayoutTiming()
	reply.Lead = int(lead / time.Millisecond)
	s.lead = lead
	reply.URL, err = s.listen()
	return reply, err
}

func (s *airPlaySession) end(err error) {
	select {
	case s.ended <- err:
	default:
	}
}

func (s *airPlaySession) listen() (string, error) {
	listener, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		return "", err
	}
	token := make([]byte, 16)
	if _, err := rand.Read(token); err != nil {
		return "", err
	}
	path := "/" + hex.EncodeToString(token)
	mux := http.NewServeMux()
	mux.Handle(path, websocket.Server{Handler: s.receive})
	server := &http.Server{Handler: mux}
	context.AfterFunc(s.ctx, func() { _ = server.Close() })
	go func() { _ = server.Serve(listener) }()
	return "ws://" + listener.Addr().String() + path, nil
}

func (s *airPlaySession) receive(page *websocket.Conn) {
	context.AfterFunc(s.ctx, func() { _ = page.Close() })
	page.MaxPayloadBytes = 16 << 20
	mixer := &pcmMixer{out: s.audio}
	first := true
	var clock time.Time
	for {
		var data []byte
		if err := websocket.Message.Receive(page, &data); err != nil {
			return
		}
		if len(data) > 0 && data[0] == '{' {
			var message struct {
				Clock *float64 `json:"clock"`
				Audio struct {
					Stream byte    `json:"stream"`
					Rate   float64 `json:"rate"`
				} `json:"audio"`
			}
			if json.Unmarshal(data, &message) != nil {
				continue
			}
			if message.Clock != nil {
				clock = time.Now().Add(-millis(*message.Clock))
			}
			if message.Audio.Rate >= 8000 {
				mixer.open(message.Audio.Stream, message.Audio.Rate)
			}
			continue
		}
		if len(data) <= 12 || clock.IsZero() {
			continue
		}
		stamp := math.Float64frombits(binary.LittleEndian.Uint64(data[4:]))
		switch data[0] {
		case 1:
			captured := clock.Add(millis(stamp))
			if first {
				captured = time.Now().Add(-s.lead)
				first = false
			}
			select {
			case s.video <- airplay.VideoAccessUnit{AnnexB: data[12:], PTS: captured}:
			case <-s.ctx.Done():
				return
			}
			if websocket.JSON.Send(page, map[string]float64{"sent": stamp}) != nil {
				return
			}
		case 2:
			mixer.add(data[1], data[12:], time.Now())
		}
	}
}

func millis(value float64) time.Duration { return time.Duration(value * float64(time.Millisecond)) }
