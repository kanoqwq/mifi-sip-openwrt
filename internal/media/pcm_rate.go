package media

// ConvertPCMRate bridges 8 kHz and 16 kHz mono telephony PCM.
func ConvertPCMRate(pcm []int16, from, to int) []int16 {
	if from == to || from == 0 || to == 0 {
		return pcm
	}
	if to == 8000 {
		out := make([]int16, len(pcm)/2)
		for i := range out {
			out[i] = int16((int32(pcm[2*i]) + int32(pcm[2*i+1])) / 2)
		}
		return out
	}
	out := make([]int16, len(pcm)*2)
	for i, sample := range pcm {
		out[2*i] = sample
		next := pcm[min(i+1, len(pcm)-1)]
		out[2*i+1] = int16((int32(sample) + int32(next)) / 2)
	}
	return out
}
