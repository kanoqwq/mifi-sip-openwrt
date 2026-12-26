package media

import (
	"math"
	"sync"
)

// EchoCanceller removes the SIP client's injected PCM from the cellular
// capture without suppressing unrelated far-end speech.
//
// A measured E5 call showed a highly linear return (correlation 0.958), delayed
// by about 266 ms and scaled to roughly 0.48. The exact scheduling offset can
// move between calls, so each frame searches recent reference history rather
// than baking in that one measurement.
type EchoCanceller struct {
	mu           sync.Mutex
	reference    []int16
	captured     []int16
	locked       bool
	delay        int
	coefficients echoFilter
}

type EchoCancelResult struct {
	Cancelled   bool
	Delay       int
	Correlation float64
	Scale       float64
}

const echoFilterTaps = 5
const echoFilterHalf = echoFilterTaps / 2

type echoFilter [echoFilterTaps]float64

const (
	echoHistorySamples         = 16000 // 2 seconds at 8 kHz
	echoAnalysisSamples        = 800   // 100 ms at 8 kHz
	echoMinDelay               = 640   // 80 ms
	echoMaxDelay               = 4800  // 600 ms
	echoSearchStep             = 8
	echoMinCorrelation         = 0.55
	echoLockCorrelation        = 0.82
	echoAdaptCorrelation       = 0.90
	echoGainTrackCorrelation   = 0.92
	echoWindowGainCorrelation  = 0.80
	echoCurrentGainCorrelation = 0.60
	echoMinReferenceRMS        = 80
	echoCoefficientAlpha       = 0.10
	echoGainTrackAlpha         = 0.50
	echoMinGainScale           = 0.75
	echoMaxGainScale           = 1.25
	echoDelaySwitchMargin      = 0.08
)

func NewEchoCanceller() *EchoCanceller {
	return &EchoCanceller{
		reference: make([]int16, 0, echoHistorySamples),
		captured:  make([]int16, 0, echoAnalysisSamples),
	}
}

func (e *EchoCanceller) PushReference(pcm []int16) {
	e.mu.Lock()
	e.reference = append(e.reference, pcm...)
	if excess := len(e.reference) - echoHistorySamples; excess > 0 {
		copy(e.reference, e.reference[excess:])
		e.reference = e.reference[:echoHistorySamples]
	}
	e.mu.Unlock()
}

// Reset discards alignment and filter state after the actual injection path
// breaks or restarts. Reference samples from before an ALSA/WebSocket gap no
// longer share a reliable clock with the returned capture and must not be used.
func (e *EchoCanceller) Reset() {
	e.mu.Lock()
	e.reference = e.reference[:0]
	e.captured = e.captured[:0]
	e.locked = false
	e.delay = 0
	e.coefficients = echoFilter{}
	e.mu.Unlock()
}

func (e *EchoCanceller) Cancel(captured []int16) EchoCancelResult {
	if len(captured) < 8 {
		return EchoCancelResult{}
	}
	e.mu.Lock()
	e.captured = append(e.captured, captured...)
	if excess := len(e.captured) - echoAnalysisSamples; excess > 0 {
		copy(e.captured, e.captured[excess:])
		e.captured = e.captured[:echoAnalysisSamples]
	}
	reference := append([]int16(nil), e.reference...)
	analysis := append([]int16(nil), e.captured...)
	locked := e.locked
	lockedDelay := e.delay
	lockedCoefficients := e.coefficients
	e.mu.Unlock()

	frame := len(analysis)
	maxDelay := echoMaxDelay
	if available := len(reference) - frame - echoFilterHalf; maxDelay > available {
		maxDelay = available
	}
	if maxDelay < echoMinDelay {
		return EchoCancelResult{}
	}

	bestDelay := 0
	bestCorrelation := 0.0
	for delay := echoMinDelay; delay <= maxDelay; delay += echoSearchStep {
		correlation, enoughEnergy := echoCorrelation(reference, analysis, delay)
		if enoughEnergy && correlation > bestCorrelation {
			bestCorrelation = correlation
			bestDelay = delay
		}
	}
	if bestDelay == 0 && !locked {
		return EchoCancelResult{}
	}

	if bestDelay != 0 {
		refineStart := bestDelay - echoSearchStep + 1
		if refineStart < echoMinDelay {
			refineStart = echoMinDelay
		}
		refineEnd := bestDelay + echoSearchStep - 1
		if refineEnd > maxDelay {
			refineEnd = maxDelay
		}
		for delay := refineStart; delay <= refineEnd; delay++ {
			correlation, enoughEnergy := echoCorrelation(reference, analysis, delay)
			if enoughEnergy && correlation > bestCorrelation {
				bestCorrelation = correlation
				bestDelay = delay
			}
		}
	}
	if bestCorrelation < echoMinCorrelation && !locked {
		return EchoCancelResult{Delay: bestDelay, Correlation: bestCorrelation}
	}

	selectedDelay := bestDelay
	selectedCorrelation := bestCorrelation
	if locked {
		// A locked filter always stays on its established delay until a new
		// candidate completes confirmation, even when the old window currently
		// has too little reference energy to calculate a correlation.
		selectedDelay = lockedDelay
		selectedCorrelation = 0
		lockedCorrelation, enoughEnergy := echoCorrelation(
			reference, analysis, lockedDelay)
		if enoughEnergy {
			selectedDelay = lockedDelay
			selectedCorrelation = lockedCorrelation
		}
		// Keep the established delay unless the old alignment has clearly
		// broken. A one-sample delay hop changes the phase of the subtraction
		// abruptly and was audible as a rough edge on otherwise clean speech.
		switchWanted := bestCorrelation >= echoLockCorrelation &&
			(!enoughEnergy || lockedCorrelation < echoMinCorrelation ||
				bestCorrelation > lockedCorrelation+echoDelaySwitchMargin)
		if switchWanted && bestDelay != lockedDelay {
			// The app injection path can move by exactly one 20 ms AudioTrack
			// period. Once a new alignment is strongly and unambiguously better,
			// switch immediately; waiting several frames leaves a loud inverted
			// residual. The high correlation and improvement margin still stop
			// unrelated double-talk speech from steering the delay.
			selectedDelay = bestDelay
			selectedCorrelation = bestCorrelation
			locked = false
		}

		// Low capture correlation is normal during double talk: the cellular
		// party is unrelated to the injected SIP reference. Once a reliable
		// digital path is locked, keep subtracting its frozen prediction for as
		// long as the aligned reference itself is active. Only adaptation and
		// delay movement remain correlation-gated.
		if !echoReferenceActive(reference, len(analysis), selectedDelay) {
			return EchoCancelResult{
				Delay:       selectedDelay,
				Correlation: selectedCorrelation,
			}
		}
	}

	coefficients := lockedCoefficients
	switch {
	case !locked:
		candidate, ok := fitEchoFilter(reference, analysis, selectedDelay)
		if !ok {
			return EchoCancelResult{
				Delay:       selectedDelay,
				Correlation: selectedCorrelation,
			}
		}
		// Do not acquire or move the filter from a weak match. During double
		// talk that match contains real far-end speech and learning it is what
		// makes the listener sound hoarse.
		if selectedCorrelation < echoLockCorrelation {
			return EchoCancelResult{
				Delay:       selectedDelay,
				Correlation: selectedCorrelation,
			}
		}
		coefficients = candidate
	case selectedCorrelation >= echoAdaptCorrelation &&
		currentEchoCorrelation(reference, captured, selectedDelay) >=
			echoAdaptCorrelation:
		candidate, ok := fitEchoFilter(reference, analysis, selectedDelay)
		if !ok {
			break
		}
		// The echo path changes slowly. Smooth high-confidence updates instead
		// of fitting an unrelated filter every 20 ms; during probable double
		// talk the established coefficients remain frozen.
		for i := range coefficients {
			coefficients[i] += echoCoefficientAlpha *
				(candidate[i] - coefficients[i])
		}
	}

	e.mu.Lock()
	e.locked = true
	e.delay = selectedDelay
	e.coefficients = coefficients
	e.mu.Unlock()

	currentCorrelation := currentEchoCorrelation(
		reference, captured, selectedDelay)
	analysisStart := len(reference) - selectedDelay - len(analysis)
	start := len(reference) - selectedDelay - len(captured)
	scale := 1.0
	gainThreshold := echoGainTrackCorrelation
	if len(analysis) >= echoAnalysisSamples {
		gainThreshold = echoWindowGainCorrelation
	}
	if selectedCorrelation >= gainThreshold &&
		currentCorrelation >= echoCurrentGainCorrelation {
		// Loud SIP speech can make the vendor DSP compress or expand the
		// returned incall-music without changing the echo path's shape. Track
		// that one-dimensional gain more quickly than the FIR taps. The
		// correlation gate and tight clamp prevent real far-end speech from
		// driving this correction during double talk. Once 100 ms is
		// available, the longer fit can safely use a lower correlation gate:
		// unrelated far-end speech averages out instead of steering one frame.
		if optimal, ok := fitEchoScale(
			reference, analysis, analysisStart, coefficients); ok {
			if optimal < echoMinGainScale {
				optimal = echoMinGainScale
			} else if optimal > echoMaxGainScale {
				optimal = echoMaxGainScale
			}
			scale += echoGainTrackAlpha * (optimal - scale)
		}
	}
	for i, sample := range captured {
		predicted := predictEcho(reference, start+i, coefficients)
		clean := int(math.Round(float64(sample) - scale*predicted))
		if clean > math.MaxInt16 {
			clean = math.MaxInt16
		} else if clean < math.MinInt16 {
			clean = math.MinInt16
		}
		captured[i] = int16(clean)
	}
	return EchoCancelResult{
		Cancelled:   true,
		Delay:       selectedDelay,
		Correlation: selectedCorrelation,
		Scale:       scale,
	}
}

func echoReferenceActive(reference []int16, capturedLength int, delay int) bool {
	start := len(reference) - delay - capturedLength
	if start < 1 || start+capturedLength >= len(reference) {
		return false
	}
	var energy float64
	for _, sample := range reference[start : start+capturedLength] {
		value := float64(sample)
		energy += value * value
	}
	minEnergy := float64(capturedLength *
		echoMinReferenceRMS * echoMinReferenceRMS)
	return energy >= minEnergy
}

func fitEchoScale(
	reference []int16,
	captured []int16,
	start int,
	coefficients echoFilter,
) (float64, bool) {
	var dot, predictedEnergy float64
	for i, sample := range captured {
		predicted := predictEcho(reference, start+i, coefficients)
		dot += predicted * float64(sample)
		predictedEnergy += predicted * predicted
	}
	if predictedEnergy < 1 {
		return 0, false
	}
	scale := dot / predictedEnergy
	return scale, scale > 0
}

func echoCorrelation(reference []int16, captured []int16, delay int) (float64, bool) {
	start := len(reference) - delay - len(captured)
	if start < 1 || start+len(captured) >= len(reference) {
		return 0, false
	}
	var dot, referenceEnergy, capturedEnergy float64
	for i, sample := range captured {
		x := float64(reference[start+i])
		y := float64(sample)
		dot += x * y
		referenceEnergy += x * x
		capturedEnergy += y * y
	}
	minEnergy := float64(len(captured) * echoMinReferenceRMS * echoMinReferenceRMS)
	if referenceEnergy < minEnergy || capturedEnergy == 0 || dot <= 0 {
		return 0, false
	}
	return dot / math.Sqrt(referenceEnergy*capturedEnergy), true
}

func currentEchoCorrelation(
	reference []int16,
	captured []int16,
	delay int,
) float64 {
	correlation, enoughEnergy := echoCorrelation(reference, captured, delay)
	if !enoughEnergy {
		return 0
	}
	return correlation
}

func predictEcho(reference []int16, centre int, coefficients echoFilter) float64 {
	var predicted float64
	for tap, coefficient := range coefficients {
		predicted += coefficient *
			float64(reference[centre+tap-echoFilterHalf])
	}
	return predicted
}

// fitEchoFilter performs a small ridge-regression fit around the selected
// delay. Cross-validation on the E5's real digital return improved from about
// 26.0 dB with three taps to 28.6 dB with five; longer filters added less than
// 0.6 dB while increasing the chance of fitting unrelated double-talk audio.
func fitEchoFilter(reference []int16, captured []int16, delay int) (echoFilter, bool) {
	var matrix [echoFilterTaps][echoFilterTaps]float64
	var rhs echoFilter
	start := len(reference) - delay - len(captured)
	if start < echoFilterHalf ||
		start+len(captured)+echoFilterHalf > len(reference) {
		return echoFilter{}, false
	}
	for i, sample := range captured {
		var x echoFilter
		for tap := range x {
			x[tap] = float64(reference[start+i+tap-echoFilterHalf])
		}
		y := float64(sample)
		for row := 0; row < echoFilterTaps; row++ {
			rhs[row] += x[row] * y
			for column := 0; column < echoFilterTaps; column++ {
				matrix[row][column] += x[row] * x[column]
			}
		}
	}
	var trace float64
	for i := 0; i < echoFilterTaps; i++ {
		trace += matrix[i][i]
	}
	if trace == 0 {
		return echoFilter{}, false
	}
	ridge := trace * 1e-4
	for i := 0; i < echoFilterTaps; i++ {
		matrix[i][i] += ridge
	}
	return solveEchoSystem(matrix, rhs)
}

func solveEchoSystem(
	matrix [echoFilterTaps][echoFilterTaps]float64,
	rhs echoFilter,
) (echoFilter, bool) {
	var augmented [echoFilterTaps][echoFilterTaps + 1]float64
	for row := 0; row < echoFilterTaps; row++ {
		copy(augmented[row][:echoFilterTaps], matrix[row][:])
		augmented[row][echoFilterTaps] = rhs[row]
	}
	for column := 0; column < echoFilterTaps; column++ {
		pivot := column
		for row := column + 1; row < echoFilterTaps; row++ {
			if math.Abs(augmented[row][column]) > math.Abs(augmented[pivot][column]) {
				pivot = row
			}
		}
		if math.Abs(augmented[pivot][column]) < 1e-9 {
			return echoFilter{}, false
		}
		augmented[column], augmented[pivot] = augmented[pivot], augmented[column]
		scale := augmented[column][column]
		for i := column; i <= echoFilterTaps; i++ {
			augmented[column][i] /= scale
		}
		for row := 0; row < echoFilterTaps; row++ {
			if row == column {
				continue
			}
			scale = augmented[row][column]
			for i := column; i <= echoFilterTaps; i++ {
				augmented[row][i] -= scale * augmented[column][i]
			}
		}
	}
	var solution echoFilter
	for i := range solution {
		solution[i] = augmented[i][echoFilterTaps]
	}
	return solution, true
}
