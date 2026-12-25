package main

import (
	"encoding/binary"
	"math"
	"time"

	"doubletake/airplay"
)

const (
	airPlayRate    = 44100
	resampleTaps   = 32
	resamplePhases = 512
	mixerQueue     = airPlayRate / 10 * 2
)

type resampler struct {
	step     float64
	position float64
	table    [][resampleTaps]float32
	history  []float32
}

func newResampler(rate float64) *resampler {
	r := &resampler{step: rate / airPlayRate}
	if rate == airPlayRate {
		return r
	}
	cutoff := math.Min(1, airPlayRate/rate) * 0.94
	r.table = make([][resampleTaps]float32, resamplePhases+1)
	for phase := range r.table {
		var weights [resampleTaps]float64
		sum := 0.0
		for tap := range weights {
			x := float64(tap-resampleTaps/2+1) - float64(phase)/resamplePhases
			window := 0.5 + 0.5*math.Cos(2*math.Pi*x/(resampleTaps+1))
			weight := cutoff * window
			if x != 0 {
				weight = math.Sin(math.Pi*cutoff*x) / (math.Pi * x) * window
			}
			weights[tap] = weight
			sum += weight
		}
		for tap, weight := range weights {
			r.table[phase][tap] = float32(weight / sum)
		}
	}
	r.history = make([]float32, resampleTaps*2)
	return r
}

func (r *resampler) run(samples []float32) []float32 {
	if r.table == nil {
		return samples
	}
	r.history = append(r.history, samples...)
	frames := len(r.history) / 2
	out := make([]float32, 0, int(float64(len(samples))/r.step)+4)
	for int(r.position)+resampleTaps <= frames {
		start := int(r.position)
		weights := &r.table[int((r.position-float64(start))*resamplePhases+0.5)]
		var left, right float32
		for tap, weight := range weights {
			left += weight * r.history[(start+tap)*2]
			right += weight * r.history[(start+tap)*2+1]
		}
		out = append(out, left, right)
		r.position += r.step
	}
	used := int(r.position)
	r.history = append(r.history[:0], r.history[used*2:]...)
	r.position -= float64(used)
	return out
}

type mixerStream struct {
	resampler *resampler
	queue     []float32
	heard     time.Time
}

type pcmMixer struct {
	out     chan airplay.PCMBlock
	streams map[byte]*mixerStream
	lead    *mixerStream
}

func (m *pcmMixer) open(id byte, rate float64) {
	if m.streams == nil {
		m.streams = map[byte]*mixerStream{}
	}
	m.streams[id] = &mixerStream{resampler: newResampler(rate)}
}

func (m *pcmMixer) add(id byte, data []byte, now time.Time) {
	stream := m.streams[id]
	if stream == nil || len(data)%4 != 0 {
		return
	}
	samples := make([]float32, len(data)/2)
	for i := range samples {
		samples[i] = float32(int16(binary.LittleEndian.Uint16(data[i*2:])))
	}
	samples = stream.resampler.run(samples)
	stream.heard = now
	if m.lead == nil || now.Sub(m.lead.heard) > 100*time.Millisecond {
		m.lead = stream
	}
	if stream != m.lead {
		stream.queue = append(stream.queue, samples...)
		if extra := len(stream.queue) - mixerQueue; extra > 0 {
			stream.queue = append(stream.queue[:0], stream.queue[extra:]...)
		}
		return
	}
	if len(samples) == 0 {
		return
	}
	mixed := append([]float32(nil), samples...)
	for _, other := range m.streams {
		if other == stream {
			continue
		}
		count := min(len(mixed), len(other.queue))
		for i, sample := range other.queue[:count] {
			mixed[i] += sample
		}
		other.queue = append(other.queue[:0], other.queue[count:]...)
	}
	block := make([]byte, len(mixed)*2)
	for i, sample := range mixed {
		binary.LittleEndian.PutUint16(block[i*2:], uint16(int16(math.Round(float64(max(-32768, min(32767, sample)))))))
	}
	select {
	case m.out <- airplay.PCMBlock{Samples: block, PTS: now.Add(-time.Duration(len(mixed)/2) * time.Second / airPlayRate)}:
	default:
	}
}
