package media

import (
	"math"
	"math/rand"
	"testing"
)

func TestEchoCancellerRemovesCorrelatedReturn(t *testing.T) {
	const (
		history = 8000
		delay   = 2128
		frame   = 160
	)
	random := rand.New(rand.NewSource(7))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(6001) - 3000)
	}
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	start := history - delay - frame
	captured := make([]int16, frame)
	for i := range captured {
		farEnd := int16(120 * math.Sin(2*math.Pi*float64(i)/37))
		echo := int16(float64(reference[start+i]) * 0.48)
		captured[i] = echo + farEnd
	}
	before := echoTestRMS(captured)
	result := canceller.Cancel(captured)
	if !result.Cancelled {
		t.Fatalf("Cancel did not recognize synthetic echo: delay=%d corr=%.3f",
			result.Delay, result.Correlation)
	}
	if delta := result.Delay - delay; delta < -1 || delta > 1 {
		t.Fatalf("delay=%d, want approximately %d", result.Delay, delay)
	}
	if after := echoTestRMS(captured); after >= before/5 {
		t.Fatalf("residual RMS %.1f, want less than one fifth of %.1f", after, before)
	}
}

func TestEchoCancellerModelsFiveTapBroadbandReturn(t *testing.T) {
	const (
		history = 8000
		delay   = 2128
		frame   = 160
	)
	path := echoFilter{0.04, -0.08, 0.44, 0.13, 0.03}
	random := rand.New(rand.NewSource(9))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(10001) - 5000)
	}
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	start := history - delay - frame
	captured := make([]int16, frame)
	for i := range captured {
		var returned float64
		for tap, coefficient := range path {
			returned += coefficient *
				float64(reference[start+i+tap-echoFilterHalf])
		}
		captured[i] = int16(returned)
	}
	before := echoTestRMS(captured)
	result := canceller.Cancel(captured)
	if !result.Cancelled {
		t.Fatalf("five-tap return was not cancelled: %+v", result)
	}
	if after := echoTestRMS(captured); after >= before/20 {
		t.Fatalf("five-tap residual RMS %.1f, want less than 1/20 of %.1f",
			after, before)
	}
}

func TestEchoCancellerLeavesUncorrelatedFarEndAlone(t *testing.T) {
	random := rand.New(rand.NewSource(11))
	reference := make([]int16, 8000)
	captured := make([]int16, 160)
	for i := range reference {
		reference[i] = int16(random.Intn(6001) - 3000)
	}
	for i := range captured {
		captured[i] = int16(random.Intn(4001) - 2000)
	}
	original := append([]int16(nil), captured...)
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)
	result := canceller.Cancel(captured)
	if result.Cancelled {
		t.Fatalf("uncorrelated audio was cancelled at delay=%d corr=%.3f",
			result.Delay, result.Correlation)
	}
	for i := range captured {
		if captured[i] != original[i] {
			t.Fatalf("sample %d changed from %d to %d", i, original[i], captured[i])
		}
	}
}

func TestEchoCancellerFreezesFilterAndPreservesFarEndDuringDoubleTalk(t *testing.T) {
	const (
		history = 8000
		delay   = 2128
		frame   = 160
	)
	random := rand.New(rand.NewSource(19))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(6001) - 3000)
	}
	start := history - delay - frame
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	// First acquire the stable echo path without far-end speech.
	echoOnly := make([]int16, frame)
	for i := range echoOnly {
		echoOnly[i] = int16(float64(reference[start+i]) * 0.48)
	}
	if result := canceller.Cancel(echoOnly); !result.Cancelled {
		t.Fatalf("failed to acquire echo path: delay=%d corr=%.3f",
			result.Delay, result.Correlation)
	}
	learned := canceller.coefficients
	nextReference := make([]int16, frame)
	for i := range nextReference {
		nextReference[i] = int16(random.Intn(6001) - 3000)
	}
	canceller.PushReference(nextReference)
	doubleTalkStart := start + frame

	// Add enough unrelated far-end speech to lower confidence while the echo
	// is still detectable. The established filter should remove the echo but
	// must not learn the far-end signal into its coefficients.
	doubleTalk := make([]int16, frame)
	farEnd := make([]int16, frame)
	for i := range doubleTalk {
		farEnd[i] = int16(random.Intn(2401) - 1200)
		doubleTalk[i] =
			int16(float64(reference[doubleTalkStart+i])*0.48) + farEnd[i]
	}
	result := canceller.Cancel(doubleTalk)
	if !result.Cancelled {
		t.Fatalf("double-talk frame lost echo cancellation: delay=%d corr=%.3f",
			result.Delay, result.Correlation)
	}
	if result.Correlation >= echoAdaptCorrelation {
		t.Fatalf("test double-talk correlation %.3f did not enter freeze range",
			result.Correlation)
	}
	if canceller.coefficients != learned {
		t.Fatalf("filter changed during double talk: got %v, want %v",
			canceller.coefficients, learned)
	}

	residual := make([]int16, frame)
	for i := range residual {
		residual[i] = doubleTalk[i] - farEnd[i]
	}
	if errorRMS := echoTestRMS(residual); errorRMS > echoTestRMS(farEnd)/5 {
		t.Fatalf("far-end preservation error RMS %.1f is too large", errorRMS)
	}
}

func TestEchoCancellerKeepsCancellingBelowCorrelationGateAfterLock(t *testing.T) {
	const (
		history = 8000
		delay   = 2128
		frame   = 160
	)
	random := rand.New(rand.NewSource(21))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(6001) - 3000)
	}
	start := history - delay - frame
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	echoOnly := make([]int16, frame)
	for i := range echoOnly {
		echoOnly[i] = int16(float64(reference[start+i]) * 0.48)
	}
	if result := canceller.Cancel(echoOnly); !result.Cancelled {
		t.Fatalf("failed to acquire echo path: %+v", result)
	}

	nextReference := make([]int16, frame)
	for i := range nextReference {
		nextReference[i] = int16(random.Intn(6001) - 3000)
	}
	reference = append(reference, nextReference...)
	canceller.PushReference(nextReference)

	// Make the unrelated cellular party much louder than the digital echo.
	// Correlation should fall below the acquisition gate, but the frozen
	// foreground model must continue removing the known injected component.
	doubleTalk := make([]int16, frame)
	farEnd := make([]int16, frame)
	start = len(reference) - delay - frame
	for i := range doubleTalk {
		farEnd[i] = int16(random.Intn(12001) - 6000)
		doubleTalk[i] =
			int16(float64(reference[start+i])*0.48) + farEnd[i]
	}
	result := canceller.Cancel(doubleTalk)
	if result.Correlation >= echoMinCorrelation {
		t.Fatalf("test did not enter low-correlation double talk: %.3f",
			result.Correlation)
	}
	if !result.Cancelled {
		t.Fatalf("locked filter stopped during double talk: %+v", result)
	}

	residual := make([]int16, frame)
	for i := range residual {
		residual[i] = doubleTalk[i] - farEnd[i]
	}
	if errorRMS := echoTestRMS(residual); errorRMS > 80 {
		t.Fatalf("far-end preservation error RMS %.1f is too large", errorRMS)
	}
}

func TestEchoCancellerTracksLoudEchoGainWithoutFastFilterChanges(t *testing.T) {
	const (
		history = 8000
		delay   = 2128
		frame   = 160
	)
	random := rand.New(rand.NewSource(23))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(6001) - 3000)
	}
	start := history - delay - frame
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	normal := make([]int16, frame)
	for i := range normal {
		normal[i] = int16(float64(reference[start+i]) * 0.35)
	}
	if result := canceller.Cancel(normal); !result.Cancelled {
		t.Fatalf("failed to acquire normal echo path: corr=%.3f",
			result.Correlation)
	}
	beforeCoefficients := canceller.coefficients
	nextReference := make([]int16, frame)
	for i := range nextReference {
		nextReference[i] = int16(random.Intn(6001) - 3000)
	}
	canceller.PushReference(nextReference)
	loudStart := start + frame

	loud := make([]int16, frame)
	for i := range loud {
		loud[i] = int16(float64(reference[loudStart+i]) * 0.55)
	}
	before := echoTestRMS(loud)
	result := canceller.Cancel(loud)
	if !result.Cancelled {
		t.Fatalf("loud echo was not cancelled: corr=%.3f", result.Correlation)
	}
	if result.Scale <= 1 {
		t.Fatalf("loud echo scale %.3f did not track the gain increase", result.Scale)
	}
	if after := echoTestRMS(loud); after >= before/3 {
		t.Fatalf("loud residual RMS %.1f, want less than one third of %.1f",
			after, before)
	}
	for i, coefficient := range canceller.coefficients {
		if math.Abs(coefficient-beforeCoefficients[i]) > 0.03 {
			t.Fatalf("FIR tap %d jumped from %.4f to %.4f",
				i, beforeCoefficients[i], coefficient)
		}
	}
}

func TestEchoCancellerUsesWindowForLoudNoisyGainTracking(t *testing.T) {
	const (
		history = 10000
		delay   = 2128
		frame   = 160
	)
	random := rand.New(rand.NewSource(31))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(8001) - 4000)
	}
	start := history - delay - frame
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	acquire := make([]int16, frame)
	for i := range acquire {
		acquire[i] = int16(float64(reference[start+i]) * 0.35)
	}
	if result := canceller.Cancel(acquire); !result.Cancelled {
		t.Fatalf("failed to acquire echo path: corr=%.3f", result.Correlation)
	}

	var result EchoCancelResult
	for windowFrame := 1; windowFrame <= echoAnalysisSamples/frame; windowFrame++ {
		nextReference := make([]int16, frame)
		for i := range nextReference {
			nextReference[i] = int16(random.Intn(8001) - 4000)
		}
		canceller.PushReference(nextReference)

		loudNoisy := make([]int16, frame)
		frameStart := start + windowFrame*frame
		for i := range loudNoisy {
			noise := int16(random.Intn(2401) - 1200)
			loudNoisy[i] =
				int16(float64(reference[frameStart+i])*0.55) + noise
		}
		result = canceller.Cancel(loudNoisy)
	}
	if !result.Cancelled {
		t.Fatalf("windowed loud echo was not cancelled: corr=%.3f",
			result.Correlation)
	}
	if result.Correlation >= echoGainTrackCorrelation ||
		result.Correlation < echoWindowGainCorrelation {
		t.Fatalf("test correlation %.3f is outside the window-only range",
			result.Correlation)
	}
	if result.Scale <= 1 {
		t.Fatalf("windowed gain scale %.3f did not track the loud echo",
			result.Scale)
	}
}

func TestEchoCancellerResetDropsStaleClockAndFilterState(t *testing.T) {
	canceller := NewEchoCanceller()
	canceller.reference = append(canceller.reference, 1, 2, 3)
	canceller.captured = append(canceller.captured, 4, 5)
	canceller.locked = true
	canceller.delay = 2128
	canceller.coefficients = echoFilter{0.02, 0.1, 0.5, 0.1, 0.02}

	canceller.Reset()

	if len(canceller.reference) != 0 || len(canceller.captured) != 0 {
		t.Fatal("Reset retained stale audio history")
	}
	if canceller.locked || canceller.delay != 0 ||
		canceller.coefficients != (echoFilter{}) {
		t.Fatalf("Reset retained alignment state: %+v", canceller)
	}
}

func TestEchoCancellerMovesImmediatelyToStrongBetterDelay(t *testing.T) {
	const (
		history  = 10000
		oldDelay = 2128
		newDelay = 1760
		frame    = 160
	)
	random := rand.New(rand.NewSource(41))
	reference := make([]int16, history)
	for i := range reference {
		reference[i] = int16(random.Intn(8001) - 4000)
	}
	canceller := NewEchoCanceller()
	canceller.PushReference(reference)

	oldCapture := make([]int16, frame)
	start := len(reference) - oldDelay - frame
	for i := range oldCapture {
		oldCapture[i] = int16(float64(reference[start+i]) * 0.48)
	}
	if result := canceller.Cancel(oldCapture); !result.Cancelled {
		t.Fatalf("failed to acquire old delay: %+v", result)
	}

	next := make([]int16, frame)
	for i := range next {
		next[i] = int16(random.Intn(8001) - 4000)
	}
	reference = append(reference, next...)
	canceller.PushReference(next)
	canceller.captured = canceller.captured[:0]

	newCapture := make([]int16, frame)
	start = len(reference) - newDelay - frame
	for i := range newCapture {
		newCapture[i] = int16(float64(reference[start+i]) * 0.48)
	}
	result := canceller.Cancel(newCapture)
	if !result.Cancelled || canceller.delay != newDelay {
		t.Fatalf("strong delay move failed: result=%+v delay=%d",
			result, canceller.delay)
	}
}

func echoTestRMS(pcm []int16) float64 {
	var energy float64
	for _, sample := range pcm {
		value := float64(sample)
		energy += value * value
	}
	return math.Sqrt(energy / float64(len(pcm)))
}
