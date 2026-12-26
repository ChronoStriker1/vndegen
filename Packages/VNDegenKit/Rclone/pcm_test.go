package main

import (
	"encoding/binary"
	"math"
	"testing"
	"time"

	"doubletake/airplay"
)

func tone(rate, hertz, amplitude float64, frames, offset int) []byte {
	data := make([]byte, frames*4)
	for i := range frames {
		sample := uint16(int16(amplitude * math.Sin(2*math.Pi*hertz*float64(i+offset)/rate)))
		binary.LittleEndian.PutUint16(data[i*4:], sample)
		binary.LittleEndian.PutUint16(data[i*4+2:], sample)
	}
	return data
}

func collect(m *pcmMixer) []float64 {
	var left []float64
	for len(m.out) > 0 {
		block := (<-m.out).Samples
		for i := 0; i < len(block); i += 4 {
			left = append(left, float64(int16(binary.LittleEndian.Uint16(block[i:]))))
		}
	}
	return left
}

func level(samples []float64, hertz float64) float64 {
	var re, im float64
	for i, sample := range samples {
		angle := 2 * math.Pi * hertz * float64(i) / 44100
		re += sample * math.Cos(angle)
		im += sample * math.Sin(angle)
	}
	return 2 * math.Hypot(re, im) / float64(len(samples))
}

func TestOneSecondAt48kHzBecomes44100FramesOfTheSameTone(t *testing.T) {
	m := &pcmMixer{out: make(chan airplay.PCMBlock, 1000)}
	m.open(0, 48000)
	for offset := 0; offset < 48000; offset += 256 {
		m.add(0, tone(48000, 1000, 10000, 256, offset), time.Now())
	}
	left := collect(m)
	if len(left) < 44050 || len(left) > 44300 {
		t.Fatalf("got %d frames", len(left))
	}
	settled := left[441 : 441+44100-441*10]
	if got := level(settled, 1000); math.Abs(got-10000) > 50 {
		t.Fatalf("1 kHz level is %.0f, want 10000", got)
	}
	var energy float64
	for _, sample := range settled {
		energy += sample * sample
	}
	if rms := math.Sqrt(energy / float64(len(settled))); math.Abs(rms-7071) > 40 {
		t.Fatalf("RMS is %.0f, want 7071", rms)
	}
}

func TestSoundFromTwoContextsIsMixed(t *testing.T) {
	m := &pcmMixer{out: make(chan airplay.PCMBlock, 1000)}
	m.open(0, 44100)
	m.open(1, 48000)
	now := time.Now()
	for i := range 160 {
		m.add(0, tone(44100, 500, 8000, 294, i*294), now)
		m.add(1, tone(48000, 2000, 4000, 320, i*320), now)
	}
	left := collect(m)[4410:]
	left = left[:len(left)/4410*4410]
	if low, high := level(left, 500), level(left, 2000); math.Abs(low-8000) > 80 || math.Abs(high-4000) > 80 {
		t.Fatalf("levels are %.0f and %.0f, want 8000 and 4000", low, high)
	}
}

func TestAnotherContextTakesOverWhenTheFirstGoesQuiet(t *testing.T) {
	m := &pcmMixer{out: make(chan airplay.PCMBlock, 1000)}
	m.open(0, 44100)
	m.open(1, 44100)
	now := time.Now()
	m.add(0, tone(44100, 500, 8000, 256, 0), now)
	collect(m)
	m.add(1, tone(44100, 500, 8000, 256, 0), now.Add(10*time.Millisecond))
	if got := len(collect(m)); got != 0 {
		t.Fatalf("got %d frames while the first context leads, want 0", got)
	}
	m.add(1, tone(44100, 500, 8000, 256, 256), now.Add(200*time.Millisecond))
	if got := len(collect(m)); got != 256 {
		t.Fatalf("got %d frames, want 256", got)
	}
}
