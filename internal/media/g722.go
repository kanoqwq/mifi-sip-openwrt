package media

import "github.com/gotranspile/g722"

const g722WindowTicks = 12 * samplesPerPkt

type g722Byte struct {
	ts       uint32
	data     byte
	occupied bool
}

// G.722 encodes two PCM samples per 8 kHz RTP clock tick. Store the
// encoded bytes by timestamp so packet sizes need not match playout frames.
type g722Window struct {
	slots        [2048]g722Byte
	decoder      *g722.Decoder
	ssrc, cursor uint32
	buffering    bool
	emptyFrames  int
}

func (w *g722Window) push(ssrc, ts uint32, payload []byte) {
	if len(payload) > g722WindowTicks {
		return
	}
	offset := int32(ts - w.cursor)
	if w.decoder == nil || ssrc != w.ssrc || offset >= g722WindowTicks {
		*w = g722Window{decoder: g722.NewDecoder(64000, 0), ssrc: ssrc, cursor: ts, buffering: true}
	} else if w.buffering && offset < 0 && offset >= -samplesPerPkt {
		w.cursor = ts
	}
	for i, data := range payload {
		pos := ts + uint32(i)
		diff := int32(pos - w.cursor)
		if diff >= 0 && diff < g722WindowTicks {
			slot := &w.slots[pos%uint32(len(w.slots))]
			if !slot.occupied || slot.ts != pos {
				*slot = g722Byte{ts: pos, data: data, occupied: true}
			}
		}
	}
}

func (w *g722Window) play() []int16 {
	if w.decoder == nil {
		return nil
	}
	if w.buffering {
		w.buffering = false
		return nil
	}
	var data [samplesPerPkt]byte
	var present [samplesPerPkt]bool
	for i := range data {
		ts := w.cursor + uint32(i)
		slot := &w.slots[ts%uint32(len(w.slots))]
		if slot.occupied && slot.ts == ts {
			data[i], present[i] = slot.data, true
			slot.occupied = false
		}
	}
	w.cursor += samplesPerPkt
	pcm := make([]int16, samplesPerPkt*2)
	w.emptyFrames++
	for start := 0; start < len(data); {
		if !present[start] {
			start++
			continue
		}
		end := start + 1
		for end < len(data) && present[end] {
			end++
		}
		w.decoder.Decode(pcm[start*2:end*2], data[start:end])
		w.emptyFrames = 0
		start = end
	}
	if w.emptyFrames >= g722WindowTicks/samplesPerPkt {
		*w = g722Window{}
	}
	return pcm
}
