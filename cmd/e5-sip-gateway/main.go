package main

import (
	"context"
	"encoding/json"
	"flag"
	"fmt"
	"log"
	"os"
	"os/signal"
	"path/filepath"
	"sort"
	"strconv"
	"sync"
	"sync/atomic"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/adminsocket"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/control"
	"github.com/kanoqwq/e5-sip-gateway/internal/delivery"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/mailbox"
	"github.com/kanoqwq/e5-sip-gateway/internal/media"
	"github.com/kanoqwq/e5-sip-gateway/internal/mu300audio"
	"github.com/kanoqwq/e5-sip-gateway/internal/notifications"
	"github.com/kanoqwq/e5-sip-gateway/internal/openapi"
	"github.com/kanoqwq/e5-sip-gateway/internal/panel"
	"github.com/kanoqwq/e5-sip-gateway/internal/phonebook"
	"github.com/kanoqwq/e5-sip-gateway/internal/platform"
	"github.com/kanoqwq/e5-sip-gateway/internal/pro"
	"github.com/kanoqwq/e5-sip-gateway/internal/proaudio"
	"github.com/kanoqwq/e5-sip-gateway/internal/provision"
	"github.com/kanoqwq/e5-sip-gateway/internal/recordings"
	"github.com/kanoqwq/e5-sip-gateway/internal/voicepcm"
	"github.com/kanoqwq/e5-sip-gateway/internal/watch"
	"github.com/kanoqwq/e5-sip-gateway/internal/webphone"
	"github.com/kanoqwq/e5-sip-gateway/internal/yak"
)

func main() {
	if err := run(); err != nil {
		log.Print(err)
		os.Exit(1)
	}
}
func run() error {
	if len(os.Args) < 2 {
		return fmt.Errorf("usage: e5-sip-gateway init|serve|enabled|rpc")
	}
	cmd := os.Args[1]
	if cmd == "e5-receiver-supported" {
		if platform.Detect().E5 {
			fmt.Println("1")
		}
		return nil
	}
	if cmd == "notifications-http" {
		return notifications.CGI(context.Background(), os.Stdout, os.Getenv, notifications.SocketPath)
	}
	if cmd == "api-http" {
		return openapi.CGI(context.Background(), os.Stdin, os.Stdout, os.Getenv, openapi.SocketPath)
	}
	if cmd == "provision-http" {
		provision.CGI(os.Stdout, os.Getenv("REQUEST_METHOD"), os.Getenv("QUERY_STRING"), func(token string) ([]byte, error) {
			cfg, err := config.Load("/etc/e5-sip/config.json")
			if err != nil {
				return nil, provision.ErrUnavailable
			}
			return provision.Default().Read(cfg, token)
		})
		return nil
	}
	voiceRate := 8000
	if len(os.Args) == 3 && os.Args[2] == "16000" {
		voiceRate = 16000
	}
	if cmd == "voice-play" {
		return media.RunVoicePlaybackAt(os.Stdin, os.Stdout, voiceRate)
	}
	if cmd == "voice-capture" {
		return media.RunVoiceCaptureAt(os.Stdin, os.Stdout, voiceRate)
	}
	if cmd == "mu300-voice-capture" {
		if !platform.Detect().MU300 {
			return fmt.Errorf("mu300_audio_board_mismatch")
		}
		return media.RunMU300VoiceCaptureAt(os.Stdin, os.Stdout, voiceRate)
	}
	if cmd == "voice-main" {
		return media.RunMainVoice(os.Stdin, os.Stdout)
	}
	if cmd == "voice-control-reapply" {
		if len(os.Args) != 5 {
			return fmt.Errorf("invalid_native_voice_control_request")
		}
		card, err := strconv.Atoi(os.Args[2])
		if err != nil {
			return err
		}
		value, err := strconv.ParseInt(os.Args[4], 10, 64)
		if err != nil {
			return err
		}
		actual, err := voicepcm.ReapplyNativeVoiceControl(card, os.Args[3], value)
		if err != nil {
			return err
		}
		fmt.Fprintln(os.Stdout, actual)
		return nil
	}
	if cmd == "probe" {
		if platform.Detect().MU300 {
			return json.NewEncoder(os.Stdout).Encode(mu300audio.Inspect(os.DirFS("/")))
		}
		return json.NewEncoder(os.Stdout).Encode(media.Probe())
	}
	if cmd == "pro-mixer" || cmd == "mu300-mixer" {
		if len(os.Args) != 5 {
			return fmt.Errorf("invalid_pro_mixer_request")
		}
		card, err := strconv.Atoi(os.Args[2])
		if err != nil {
			return err
		}
		var text string
		if cmd == "mu300-mixer" {
			if !platform.Detect().MU300 {
				return fmt.Errorf("mu300_audio_board_mismatch")
			}
			text, err = voicepcm.MU300Mixer(card, os.Args[3], os.Args[4])
		} else {
			text, err = voicepcm.ProMixer(card, os.Args[3], os.Args[4])
		}
		if err != nil {
			return err
		}
		fmt.Print(text)
		return nil
	}
	if cmd == "rpc" && len(os.Args) > 2 && os.Args[2] == "list" {
		return json.NewEncoder(os.Stdout).Encode(rpcMethods())
	}
	flags := flag.NewFlagSet(cmd, flag.ContinueOnError)
	path := flags.String("config", "/etc/e5-sip/config.json", "Configuration file")
	status := flags.String("status", "/run/e5-sip/status.json", "Runtime status file")
	flags.Bool("media-trial", false, "Deprecated compatibility flag; has no effect")
	audioBundle := flags.String("pro-audio-bundle", "", "Pro audio module bundle directory (auto-selected when empty)")
	if cmd == "rpc" {
		if len(os.Args) != 4 || os.Args[2] != "call" {
			return fmt.Errorf("invalid_rpc_invocation")
		}
		request, err := control.ReadRequest(os.Stdin)
		if err != nil {
			return err
		}
		result, err := (control.Service{ConfigPath: *path, StatusPath: *status, Boot: control.SystemBoot}).Invoke(os.Args[3], request)
		if err != nil {
			return json.NewEncoder(os.Stdout).Encode(map[string]any{"error": err.Error(), "ok": false})
		}
		return json.NewEncoder(os.Stdout).Encode(result)
	}
	if err := flags.Parse(os.Args[2:]); err != nil {
		return err
	}
	runtime := platform.Detect()
	if cmd == "init" {
		if runtime.Pro {
			if err := initProProfile(filepath.Dir(*path)); err != nil {
				return err
			}
		} else if runtime.MU300 {
			if err := initMU300Profile(filepath.Dir(*path), runtime.Model); err != nil {
				return err
			}
		} else {
			if err := initE5Profile(filepath.Dir(*path)); err != nil {
				return err
			}
		}
		if _, err := os.Stat(*path); err == nil {
			return nil
		} else if !os.IsNotExist(err) {
			return err
		}
		return config.Save(*path, initialConfig(runtime.NativeOwner()))
	}
	cfg, err := config.Load(*path)
	if err != nil {
		return err
	}
	if cmd == "enabled" {
		if cfg.Enabled {
			fmt.Println("1")
		} else {
			fmt.Println("0")
		}
		return nil
	}
	if cmd != "serve" {
		return fmt.Errorf("unknown_command")
	}
	if !cfg.Enabled {
		return fmt.Errorf("service_disabled")
	}
	mailStore := &mailbox.Store{Root: filepath.Join(filepath.Dir(*path), "mailbox")}
	if err = mailStore.Init(); err != nil {
		return err
	}
	mailSettings, err := mailStore.Settings()
	if err != nil {
		return err
	}
	ctx, cancel := signal.NotifyContext(context.Background(), syscall.SIGTERM, syscall.SIGINT)
	defer cancel()
	observerCtx, stopObserver := context.WithCancel(context.Background())
	defer stopObserver() // Registered before cleanup: keep observations alive while draining calls.
	srv, err := gateway.New(cfg)
	if err != nil {
		return err
	}
	book, bookErr := phonebook.Open(filepath.Join(filepath.Dir(*path), "phonebook.json"))
	if bookErr != nil {
		log.Print("phonebook_unavailable: contacts/history storage could not be opened; calls remain enabled")
	}
	srv.Phonebook = book
	backend := e5.Backend{StatusPath: cfg.VoiceStatus, Journal: &e5.CallJournal{Path: "/run/e5-sip/owned-call.json"}}
	var calls gateway.CallBackend = backend
	var proBackend *pro.Backend
	var proSMS *pro.SMS
	var proChanges <-chan struct{}
	var proAudioReady func() error
	var mu300AudioReady func() error
	proEvents := make(chan error, 1)
	watchPaths := []string{*path, cfg.VoiceStatus, "/etc/e5-sms/inbox.json"}
	inboxName := "sms-delivery.json"
	if runtime.NativeOwner() {
		proBackend, err = pro.NewBackend(pro.Owner{}, runtime.VoiceStatus, "/run/e5-sip/pro-owned-call.json", observedSlots(cfg, mailSettings, nil))
		if err != nil {
			return err
		}
		calls = proBackend
		proChanges = proBackend.Changes()
		root, e := pro.ResolveSMSRoot(ctx)
		if e != nil {
			return e
		}
		proSMS = &pro.SMS{Root: root}
		watchPaths = append([]string{*path, "/etc/mu300/sim-radio", "/etc/config/unisoc_modem"}, proSMS.InboxDirs()...)
		inboxName = "pro-sms-delivery.json"
		if runtime.Pro {
			manager := proaudio.DefaultManager()
			if *audioBundle != "" {
				manager.Dir = *audioBundle
			}
			proAudioReady = manager.Ready
			if e = manager.Prepare(ctx); e != nil {
				log.Print("Pro audio unavailable: ", e)
			}
		}
		if runtime.MU300 {
			manager := mu300audio.Manager{Root: os.DirFS("/")}
			mu300AudioReady = manager.Ready
			if e = manager.Prepare(ctx); e != nil {
				log.Print("MU300 audio unavailable: ", e)
			}
		}
		go func() { proEvents <- proBackend.Observe(observerCtx) }()
	}
	if err = calls.(interface{ Recover(context.Context) error }).Recover(ctx); err != nil {
		log.Print("Owned call recovery is pending; new calls will verify it before dialing")
	}
	srv.Calls = calls
	if proSMS != nil {
		srv.SMS = *proSMS
	} else {
		srv.SMS = backend
	}
	srv.Journal = &delivery.Store{Root: filepath.Join(filepath.Dir(*path), "sms-receipts")}
	if err = srv.Journal.Prune(time.Now()); err != nil {
		return err
	}
	alsa := &media.ALSA{ProfilePath: filepath.Join(filepath.Dir(*path), "media.json"), Listen: cfg.Listen, Pro: runtime.Pro, MU300: runtime.MU300, NativeStatusPath: runtime.VoiceStatus, ProReady: proAudioReady, MU300Ready: mu300AudioReady}
	if !runtime.NativeOwner() {
		if bridge, err := os.Stat("/usr/libexec/e5-voice-native"); err == nil && bridge.Mode().IsRegular() && bridge.Mode()&0111 != 0 {
			alsa.E5VoiceTemplate = "/usr/share/e5-sip/media/t551m.json"
		}
	}
	srv.Media = alsa
	if err = srv.OpenInbox(filepath.Join(filepath.Dir(*path), inboxName)); err != nil {
		return err
	}
	recordStore := &mailbox.Store{Root: filepath.Join(filepath.Dir(*path), "recordings"), RecordingLimit: 3600}
	if err = recordStore.Init(); err != nil {
		return err
	}
	records := &recordings.Manager{Store: recordStore, Gateway: srv}
	if err = records.Init(); err != nil {
		return err
	}
	srv.Media.(*media.ALSA).Tap = records.Tap
	go records.Run(ctx)
	defer records.Close()
	web := &webphone.Manager{Gateway: srv, Records: records}
	defer web.Close()
	controller := mailbox.NewController(srv, mailStore)
	var api *openapi.Service
	var globalIncoming atomic.Bool
	var incomingMask atomic.Uint32
	refreshSlots := func() error {
		if proBackend == nil {
			return nil
		}
		current, e := config.Load(*path)
		if e != nil {
			return e
		}
		settings, e := mailStore.Settings()
		if e != nil {
			return e
		}
		slots := web.Slots()
		if globalIncoming.Load() {
			mask := incomingMask.Load()
			for slot := 0; slot < 2; slot++ {
				if mask&(1<<slot) != 0 {
					slots = append(slots, slot)
				}
			}
		}
		if api != nil {
			slots = append(slots, api.Slots()...)
		}
		if e = proBackend.SetSIMs(observedSlots(current, settings, slots)); e != nil {
			return e
		}
		return proBackend.Refresh(ctx)
	}
	web.OnSlotsChanged = refreshSlots
	refreshIncoming := func() error {
		if proBackend == nil {
			return nil
		}
		allowed, err := pro.AllowedIncomingSlots(ctx)
		if err != nil {
			return err
		}
		var mask uint32
		for _, slot := range allowed {
			mask |= 1 << slot
		}
		incomingMask.Store(mask)
		globalIncoming.Store(true)
		return refreshSlots()
	}
	alerts := &notifications.Service{Gateway: srv, Activate: func() {
		if err := refreshIncoming(); err != nil {
			log.Print("Global incoming observer policy refresh failed; original owners and radio choices retained")
		}
	}}
	notificationsStopped := make(chan error, 1)
	management := &panel.Service{Records: records, Web: web, Store: mailStore, Controller: controller, Gateway: srv, Phonebook: book}
	management.Notifications = alerts
	apiStopped := make(chan error, 1)
	candidate := &openapi.Service{Root: filepath.Join(filepath.Dir(*path), "open-api"), Gateway: srv, Web: web, Mailbox: mailStore, Records: records, Controller: controller}
	candidate.ReadSMS = func() ([]e5.SMS, error) {
		if proSMS != nil {
			return proSMS.ReadInbox()
		}
		return e5.ReadInbox("/etc/e5-sms/inbox.json")
	}
	candidate.OnSlotsChanged = refreshSlots
	api = candidate
	if e := candidate.Init(ctx); e != nil {
		api = nil
		log.Print("Open API unavailable; existing gateway remains enabled")
	} else {
		defer api.Close()
		management.API = api
		mailStore.Changed = func(kind, id string, slot int) { api.Notify("mailbox."+kind, id, slot) }
		recordStore.Changed = func(kind, id string, slot int) { api.Notify("recordings."+kind, id, slot) }
		go func() { apiStopped <- api.Serve(ctx, openapi.SocketPath) }()
		if proBackend != nil {
			_ = refreshSlots()
		}
	}
	go controller.Run(ctx)
	if err = os.MkdirAll(filepath.Dir(adminsocket.DefaultPath), 0700); err != nil {
		return err
	}
	if err = os.Chmod(filepath.Dir(adminsocket.DefaultPath), 0700); err != nil {
		return err
	}
	go func() { notificationsStopped <- alerts.Serve(ctx, notifications.SocketPath) }()
	adminStopped := make(chan error, 1)
	go func() { adminStopped <- adminsocket.Serve(ctx, adminsocket.DefaultPath, management.Invoke) }()
	mailSettingsPath := filepath.Join(mailStore.Root, "settings.json")
	watchPaths = append(watchPaths, mailSettingsPath)
	completed := make(chan error, 1)
	go func() { completed <- srv.Serve(ctx) }()
	push := yak.NewWatcher()
	pushConfig := cfg
	var observeMu sync.Mutex
	observe := func(updated *config.Config) {
		observeMu.Lock()
		defer observeMu.Unlock()
		if updated != nil {
			pushConfig = *updated
		}
		snapshot := observeCallChange(srv, calls)
		push.Observe(ctx, snapshot, pushConfig)
	}
	observed := make(chan error, 1)
	go func() {
		observed <- watch.Files(ctx, watchPaths, func(changed string) {
			switch changed {
			case mailSettingsPath:
				controller.Changed()
				_ = refreshSlots()
			case "/etc/mu300/sim-radio", "/etc/config/unisoc_modem":
				if globalIncoming.Load() {
					_ = refreshIncoming()
				}
			case *path:
				if c, e := config.Load(*path); e == nil {
					if e = srv.ApplyConfig(c); e != nil {
						log.Print("Listener settings changed; restart required")
					}
					if proBackend != nil {
						_ = refreshSlots()
					}
					observe(&c)
				}
			case cfg.VoiceStatus:
				observe(nil)
			case "/etc/e5-sms/inbox.json":
				if messages, e := e5.ReadInbox(changed); e == nil {
					srv.ObserveSMS(messages)
					if api != nil {
						api.ObserveSMS(messages)
					}
				} else if os.IsNotExist(e) {
					srv.ObserveSMS(nil)
				}
			default:
				if proSMS != nil {
					if messages, e := proSMS.ReadInbox(); e == nil {
						srv.ObserveSMS(messages)
						if api != nil {
							api.ObserveSMS(messages)
						}
					}
				}
			}
		})
	}()
	// No AT or modem polling. Registration changes wake publication; the minute
	// timer only expires SIP registration leases and refreshes process liveness.
	heartbeat := time.NewTicker(30 * time.Second)
	defer heartbeat.Stop()
	if err = control.Publish(*status, srv, true); err != nil {
		cancel()
		return err
	}
	defer func() {
		cancel()
		srv.Close()
		drain, stop := context.WithTimeout(context.Background(), 22*time.Second)
		defer stop()
		_ = srv.Wait(drain)
		control.Publish(*status, srv, false)
	}()
	for {
		select {
		case <-notificationsStopped:
			log.Print("Global incoming notifications stopped; existing gateway remains enabled")
			notificationsStopped = nil
		case <-apiStopped:
			log.Print("Open API transport stopped; existing gateway remains enabled")
		case err := <-adminStopped:
			return err
		case err := <-completed:
			return err
		case err := <-observed:
			if err != nil {
				return fmt.Errorf("event_watch_failed: %w", err)
			}
			return nil
		case err := <-proEvents:
			if ctx.Err() != nil {
				return nil
			}
			return fmt.Errorf("pro_observer_stopped: %w", err)
		case <-proChanges:
			observe(nil)
			if err = control.Publish(*status, srv, true); err != nil {
				return err
			}
		case <-ctx.Done():
			return nil
		case <-srv.Changes():
			if err = control.Publish(*status, srv, true); err != nil {
				return err
			}
		case <-heartbeat.C:
			srv.RetrySMS()
			if err = control.Publish(*status, srv, true); err != nil {
				return err
			}
		}
	}
}

func observeCallChange(srv *gateway.Server, calls gateway.CallBackend) e5.Snapshot {
	snapshot, err := calls.Snapshot()
	if err != nil {
		// A failed observation is not proof that calls ended. Revoke the old
		// Ready=true state so UI/mailbox consumers cannot act on stale ringing.
		snapshot = e5.Snapshot{}
	}
	srv.ObserveCalls(snapshot)
	return snapshot
}

// rpcd exec derives argument types from JSON sample values, not type names.
func rpcMethods() map[string]any {
	return map[string]any{
		"contacts_list": map[string]any{"search": "", "offset": 0}, "contacts_lookup": map[string]any{"number": ""}, "contacts_save": map[string]any{"id": "", "name": "", "number": "", "note": ""}, "contacts_delete": map[string]any{"id": ""},
		"history_list": map[string]any{"search": "", "offset": 0}, "history_delete": map[string]any{"id": ""}, "history_clear": map[string]any{},
		"api_status": map[string]any{}, "api_keys": map[string]any{}, "api_settings": map[string]any{"enabled": false},
		"api_key_create": map[string]any{"name": "", "scopes": []string{}, "slots": []int{}, "expires": ""},
		"api_key_edit":   map[string]any{"id": "", "name": "", "scopes": []string{}, "slots": []int{}, "expires": ""},
		"api_key_update": map[string]any{"id": "", "enabled": false}, "api_key_rotate": map[string]any{"id": ""}, "api_key_delete": map[string]any{"id": ""},
		"status": map[string]any{}, "config": map[string]any{},
		"save":         map[string]any{"enabled": false, "listen": "", "realm": "", "advertise_ip": "", "mute_e5_receiver": false, "prefer_wideband": false},
		"yak_settings": map[string]any{},
		"yak_save":     map[string]any{"username": "", "enabled": false, "token": "", "remove": false, "mode": "", "url": "", "api_key": ""},
		"yak_test":     map[string]any{"username": ""},
		"yak_qr":       map[string]any{"username": "", "transport": ""},
		"account":      map[string]any{"username": "", "password": "", "enabled": false, "incoming": false, "sim": 0},
		"delete":       map[string]any{"username": ""}, "service": map[string]any{"action": ""},
		"provision": map[string]any{"username": "", "origin": "", "companion": ""}, "revoke": map[string]any{"username": ""},
		"addresses": map[string]any{}, "rotate": map[string]any{"username": ""},
		"web_offer": map[string]any{"sdp": "", "slot": 0}, "web_close": map[string]any{"id": ""},
		"incoming_events": map[string]any{}, "incoming_reject": map[string]any{"id": "", "slot": 0},
		"incoming_prepare": map[string]any{"id": "", "slot": 0}, "incoming_take": map[string]any{"id": ""},
		"mailbox_list": map[string]any{"search": "", "offset": 0}, "mailbox_save": map[string]any{"settings": ""},
		"mailbox_edit": map[string]any{"id": "", "title": "", "note": "", "read": false}, "mailbox_delete": map[string]any{"id": ""},
		"mailbox_audio": map[string]any{"id": "", "offset": 0}, "greeting_audio": map[string]any{"slot": 0, "offset": 0, "original": false},
		"greeting_start": map[string]any{"slot": 0}, "greeting_cancel": map[string]any{"id": ""}, "greeting_delete": map[string]any{"slot": 0},
		"recordings_list":  map[string]any{"search": "", "offset": 0},
		"recordings_save":  map[string]any{"automatic": false},
		"recordings_start": map[string]any{"id": ""}, "recordings_stop": map[string]any{"id": ""},
		"recordings_edit":   map[string]any{"id": "", "title": "", "note": "", "read": false},
		"recordings_delete": map[string]any{"id": ""}, "recordings_audio": map[string]any{"id": "", "offset": 0},
		"greeting_chunk": map[string]any{"id": "", "offset": 0, "data": "", "final": false},
	}
}

func observedSlots(cfg config.Config, settings mailbox.Settings, web []int) []int {
	seen := map[int]bool{}
	for _, slot := range accountSIMs(cfg) {
		seen[slot] = true
	}
	for slot, v := range settings.Slots {
		if v.Enabled {
			seen[slot] = true
		}
	}
	for _, slot := range web {
		seen[slot] = true
	}
	slots := []int{}
	for slot := range seen {
		slots = append(slots, slot)
	}
	sort.Ints(slots)
	return slots
}
