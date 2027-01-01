package control

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"sort"
	"strings"
	"syscall"
	"time"

	"github.com/kanoqwq/e5-sip-gateway/internal/adminsocket"
	"github.com/kanoqwq/e5-sip-gateway/internal/config"
	"github.com/kanoqwq/e5-sip-gateway/internal/e5"
	"github.com/kanoqwq/e5-sip-gateway/internal/gateway"
	"github.com/kanoqwq/e5-sip-gateway/internal/platform"
	"github.com/kanoqwq/e5-sip-gateway/internal/provision"
	"github.com/kanoqwq/e5-sip-gateway/internal/yak"
)

type Runtime struct {
	Backend       string                 `json:"backend,omitempty"`
	VoiceReady    bool                   `json:"voice_ready"`
	Calls         []map[string]any       `json:"calls"`
	Running       bool                   `json:"running"`
	Updated       time.Time              `json:"updated"`
	Listen        string                 `json:"listen"`
	Realm         string                 `json:"realm"`
	AdvertiseIP   string                 `json:"advertise_ip"`
	Registrations []gateway.Registration `json:"registrations"`
	AudioReady    bool                   `json:"audio_ready"`
	AudioReason   string                 `json:"audio_reason"`
	Bridge        map[string]any         `json:"bridge,omitempty"`
	InternalCalls []gateway.InternalCall `json:"internal_calls"`
	SMS           map[string]any         `json:"sms"`
}
type Service struct {
	ConfigPath, StatusPath string
	AdminPath              string
	Action                 func(context.Context, string) error
	Boot                   func(context.Context, bool) error
	Provision              *provision.Store
	DetectPlatform         func() platform.Runtime
}

func (s Service) runtime() platform.Runtime {
	if s.DetectPlatform != nil {
		return s.DetectPlatform()
	}
	return platform.Detect()
}

// SystemBoot synchronizes the saved enable choice with rc.common. It changes
// boot registration only; it never starts/stops a live call or audio route.
func SystemBoot(ctx context.Context, enabled bool) error {
	action := "disable"
	if enabled {
		action = "enable"
	}
	return exec.CommandContext(ctx, "/etc/init.d/e5-sip-gateway", action).Run()
}

func atomicJSON(path string, value any) error {
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(path), ".status-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(value)
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}
func Publish(path string, s *gateway.Server, running bool) error {
	c := s.Settings()
	ready, reason := s.MediaStatus()
	state := Runtime{Running: running, Updated: time.Now(), Listen: c.Listen, Realm: c.Realm, AdvertiseIP: c.AdvertiseIP, Registrations: s.Registrations(), AudioReady: ready, AudioReason: reason, Bridge: s.CallStatus(), SMS: s.SMSStatus(), Calls: []map[string]any{}}
	state.InternalCalls = s.InternalCalls()
	if runtime := platform.Detect(); runtime.NativeOwner() {
		state.Backend = runtime.Backend()
	}
	if s.Calls != nil {
		if snapshot, err := s.Calls.Snapshot(); err == nil {
			state.VoiceReady = snapshot.ObserverReady
			for _, call := range snapshot.Calls {
				state.Calls = append(state.Calls, map[string]any{"id": call.ID, "state": call.State, "direction": call.Direction, "sim": call.Card})
			}
		}
	}
	return atomicJSON(path, state)
}
func (s Service) Status() map[string]any {
	now := time.Now()
	runtime := s.runtime()
	result := map[string]any{"running": false, "audio_ready": false, "audio_reason": "media_status_unavailable", "registrations": []gateway.Registration{}, "server_time": now.UTC().Format(time.RFC3339Nano)}
	result["e5_receiver_mute_supported"] = runtime.E5
	if raw, err := os.ReadFile(s.StatusPath); err == nil {
		var r Runtime
		if json.Unmarshal(raw, &r) == nil && time.Since(r.Updated) < 90*time.Second && time.Until(r.Updated) < 5*time.Second {
			result["running"] = r.Running
			result["listen"] = r.Listen
			result["realm"] = r.Realm
			result["advertise_ip"] = r.AdvertiseIP
			result["audio_ready"] = r.AudioReady
			result["audio_reason"] = r.AudioReason
			result["bridge"] = r.Bridge
			result["internal_calls"] = r.InternalCalls
			result["sms"] = r.SMS
			result["backend"] = r.Backend
			if runtime.NativeOwner() {
				result["voice_ready"] = r.VoiceReady
				result["calls"] = r.Calls
			}
			current := []gateway.Registration{}
			for _, b := range r.Registrations {
				if now.Before(b.Expires) {
					current = append(current, b)
				}
			}
			result["registrations"] = current
		}
	}
	cfg, err := config.Load(s.ConfigPath)
	if err != nil {
		result["config_error"] = "config_unavailable"
		return result
	}
	result["enabled"] = cfg.Enabled
	if runtime.NativeOwner() {
		if _, ok := result["voice_ready"]; !ok {
			result["voice_ready"] = false
			result["calls"] = []map[string]any{}
		}
		return result
	}
	snapshot, err := e5.ReadSnapshot(cfg.VoiceStatus, time.Now())
	result["voice_ready"] = err == nil
	calls := []map[string]any{}
	if err == nil {
		for _, c := range snapshot.Calls {
			calls = append(calls, map[string]any{"id": c.ID, "state": c.State, "direction": c.Direction, "sim": c.Card})
		}
	}
	result["calls"] = calls
	return result
}
func (s Service) Invoke(method string, raw json.RawMessage) (any, error) {
	if strings.HasPrefix(method, "contacts_") || strings.HasPrefix(method, "history_") || strings.HasPrefix(method, "api_") || strings.HasPrefix(method, "recordings_") || strings.HasPrefix(method, "mailbox_") || strings.HasPrefix(method, "greeting_") || strings.HasPrefix(method, "incoming_") || method == "web_offer" || method == "web_close" {
		// rpcd appends its authenticated session metadata to exec-plugin calls.
		// Authentication is enforced by rpcd/ACL, not the private API schema.
		// Strip only that reserved transport field; retain unknown user fields
		// so the management service can still reject malformed requests.
		var params map[string]json.RawMessage
		if json.Unmarshal(raw, &params) != nil || params == nil {
			return nil, errors.New("invalid_request")
		}
		delete(params, "ubus_rpc_session")
		raw, _ = json.Marshal(params)
		path := s.AdminPath
		if path == "" {
			path = adminsocket.DefaultPath
		}
		ctx, cancel := context.WithTimeout(context.Background(), 20*time.Second)
		defer cancel()
		return adminsocket.Call(ctx, path, method, raw)
	}
	if method == "status" {
		return s.Status(), nil
	}
	cfg, err := config.Load(s.ConfigPath)
	if err != nil {
		return nil, errors.New("config_unavailable")
	}
	if method == "config" {
		return cfg.Redacted(), nil
	}
	if method == "yak_qr" {
		var request struct{ Username, Transport string }
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		png, err := yak.BindingQR(cfg, request.Username, request.Transport)
		if err != nil {
			return nil, err
		}
		return map[string]string{"png": png}, nil
	}
	if method == "yak_settings" {
		type row struct {
			Username string `json:"username"`
			Slot     int    `json:"slot"`
			Enabled  bool   `json:"enabled"`
			TokenSet bool   `json:"token_set"`
			Incoming bool   `json:"incoming"`
			Mode     string `json:"mode"`
			URL      string `json:"url"`
			KeySet   bool   `json:"key_set"`
			Ready    bool   `json:"ready"`
		}
		rows := make([]row, 0, len(cfg.Accounts))
		for _, account := range cfg.Accounts {
			push := cfg.YakPush[account.Username]
			rows = append(rows, row{
				Username: account.Username, Slot: account.SIM, Enabled: push.Enabled,
				TokenSet: push.Token != "", Incoming: account.Enabled && account.Incoming,
				Mode: push.Provider(), URL: push.URL, KeySet: push.APIKey != "", Ready: push.Ready(),
			})
		}
		return map[string]any{"accounts": rows}, nil
	}
	if method == "yak_test" {
		var request struct{ Username string }
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		ctx, cancel := context.WithTimeout(context.Background(), 9*time.Second)
		defer cancel()
		provider, err := yak.Send(ctx, cfg.YakPush[request.Username])
		if err != nil {
			return nil, err
		}
		return map[string]any{"ok": true, "provider": provider}, nil
	}
	if method == "addresses" {
		interfaces, err := net.Interfaces()
		if err != nil {
			return nil, errors.New("interface_discovery_failed")
		}
		addresses := []map[string]string{}
		for _, iface := range interfaces {
			if iface.Flags&net.FlagUp == 0 || iface.Flags&net.FlagLoopback != 0 {
				continue
			}
			items, err := iface.Addrs()
			if err != nil {
				continue
			}
			for _, item := range items {
				ip, _, err := net.ParseCIDR(item.String())
				if err == nil && ip.To4() != nil && ip.IsPrivate() {
					addresses = append(addresses, map[string]string{"interface": iface.Name, "address": ip.String()})
				}
			}
		}
		sort.Slice(addresses, func(i, j int) bool {
			return addresses[i]["interface"]+addresses[i]["address"] < addresses[j]["interface"]+addresses[j]["address"]
		})
		return map[string]any{"addresses": addresses}, nil
	}
	store := provision.Default()
	if s.Provision != nil {
		store = *s.Provision
	}
	if method == "provision" || method == "revoke" {
		var request struct{ Username, Origin, Companion string }
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		if method == "provision" {
			return store.CreatePair(cfg, request.Username, request.Companion, request.Origin)
		}
		if err := store.Revoke(request.Username); err != nil {
			return nil, err
		}
		return map[string]bool{"ok": true}, nil
	}
	if method == "service" {
		var request struct {
			Action string `json:"action"`
		}
		if json.Unmarshal(raw, &request) != nil {
			return nil, errors.New("invalid_request")
		}
		if request.Action != "start" && request.Action != "stop" && request.Action != "restart" {
			return nil, errors.New("invalid_service_action")
		}
		ctx, cancel := context.WithTimeout(context.Background(), 12*time.Second)
		defer cancel()
		if request.Action != "stop" && cfg.Enabled && s.Boot != nil {
			if err := s.Boot(ctx, true); err != nil {
				return nil, errors.New("service_boot_sync_failed")
			}
		}
		if s.Action != nil {
			err = s.Action(ctx, request.Action)
		} else {
			err = exec.CommandContext(ctx, "/etc/init.d/e5-sip-gateway", request.Action).Run()
		}
		if err != nil {
			return nil, errors.New("service_action_failed")
		}
		return map[string]bool{"ok": true}, nil
	}
	// A serialized, fresh read prevents two LuCI sessions losing each other's edits.
	lock, err := os.OpenFile(s.ConfigPath+".lock", os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		return nil, err
	}
	defer lock.Close()
	if err = syscall.Flock(int(lock.Fd()), syscall.LOCK_EX); err != nil {
		return nil, err
	}
	defer syscall.Flock(int(lock.Fd()), syscall.LOCK_UN)
	cfg, err = config.Load(s.ConfigPath)
	if err != nil {
		return nil, err
	}
	result := map[string]any{"ok": true, "restart_required": method == "save"}
	oldEnabled := cfg.Enabled
	switch method {
	case "yak_save":
		var request struct {
			Username string
			Enabled  bool
			Token    string
			Remove   bool
			Mode     string
			URL      *string
			APIKey   string `json:"api_key"`
		}
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		found := false
		for _, account := range cfg.Accounts {
			if account.Username == request.Username {
				found = true
				break
			}
		}
		if !found {
			return nil, errors.New("account_not_found")
		}
		push := cfg.YakPush[request.Username]
		if request.Remove {
			delete(cfg.YakPush, request.Username)
			return result, config.Save(s.ConfigPath, cfg)
		}
		if request.Mode != "" {
			push.Mode = request.Mode
		}
		if token := strings.TrimSpace(request.Token); token != "" {
			push.Token = token
		}
		if request.URL != nil {
			address := strings.TrimSpace(*request.URL)
			if address != "" {
				origin, err := config.YakServerOrigin(address)
				if err != nil {
					return nil, err
				}
				address = origin
			}
			if address != push.URL {
				push.APIKey = ""
			}
			push.URL = address
		}
		if key := strings.TrimSpace(request.APIKey); key != "" {
			push.APIKey = key
		}
		push.Enabled = request.Enabled
		if cfg.YakPush == nil {
			cfg.YakPush = make(map[string]config.YakPush)
		}
		cfg.YakPush[request.Username] = push
		return result, config.Save(s.ConfigPath, cfg)
	case "save":
		var request struct {
			Enabled        bool   `json:"enabled"`
			Listen         string `json:"listen"`
			Realm          string `json:"realm"`
			AdvertiseIP    string `json:"advertise_ip"`
			PreferWideband *bool  `json:"prefer_wideband"`
			MuteE5Receiver *bool  `json:"mute_e5_receiver"`
		}
		if json.Unmarshal(raw, &request) != nil {
			return nil, errors.New("invalid_request")
		}
		result["restart_required"] = cfg.Enabled != request.Enabled || cfg.Listen != request.Listen ||
			cfg.Realm != request.Realm || cfg.AdvertiseIP != request.AdvertiseIP
		if request.MuteE5Receiver != nil {
			if !s.runtime().E5 && *request.MuteE5Receiver {
				return nil, errors.New("invalid_request")
			}
			cfg.MuteE5Receiver = *request.MuteE5Receiver
		}
		if request.PreferWideband != nil {
			cfg.PreferWideband = *request.PreferWideband
		}
		cfg.Enabled = request.Enabled
		cfg.Listen = request.Listen
		cfg.Realm = request.Realm
		cfg.AdvertiseIP = request.AdvertiseIP
	case "account":
		var a config.Account
		if json.Unmarshal(raw, &a) != nil {
			return nil, errors.New("invalid_request")
		}
		found := -1
		for i, old := range cfg.Accounts {
			if old.Username == a.Username {
				found = i
				if old.SIM != a.SIM || !a.Enabled {
					delete(cfg.YakPush, a.Username)
				}
				if a.Password == "" {
					a.Password = old.Password
				}
				break
			}
		}
		if a.Password == "" {
			a.Password, err = config.NewPassword()
			if err != nil {
				return nil, err
			}
			result["password"] = a.Password
		}
		if found >= 0 {
			cfg.Accounts[found] = a
		} else {
			cfg.Accounts = append(cfg.Accounts, a)
		}
	case "delete":
		var request struct {
			Username string `json:"username"`
		}
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		accounts := []config.Account{}
		for _, a := range cfg.Accounts {
			if a.Username != request.Username {
				accounts = append(accounts, a)
			}
		}
		cfg.Accounts = accounts
		delete(cfg.YakPush, request.Username)
	case "rotate":
		var request struct{ Username string }
		if json.Unmarshal(raw, &request) != nil || request.Username == "" {
			return nil, errors.New("invalid_request")
		}
		found := false
		for i := range cfg.Accounts {
			if cfg.Accounts[i].Username == request.Username {
				password, err := config.NewPassword()
				if err != nil {
					return nil, err
				}
				cfg.Accounts[i].Password = password
				result["password"] = password
				found = true
				break
			}
		}
		if !found {
			return nil, errors.New("account_not_found")
		}
	default:
		return nil, errors.New("unknown_method")
	}
	if method == "save" && s.Boot != nil {
		if err = cfg.Validate(); err != nil {
			return nil, err
		}
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		err = s.Boot(ctx, cfg.Enabled)
		cancel()
		if err != nil {
			return nil, errors.New("service_boot_sync_failed")
		}
	}
	if err = config.Save(s.ConfigPath, cfg); err != nil {
		if method == "save" && s.Boot != nil {
			ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
			_ = s.Boot(ctx, oldEnabled)
			cancel()
		}
		return nil, err
	}
	// Request-triggered revocation also prevents changing a setting back from
	// resurrecting a previously issued code. There is no expiry polling loop.
	for _, a := range cfg.Accounts {
		if err = store.Revoke(a.Username); err != nil {
			return nil, err
		}
	}
	if method == "delete" {
		var r struct{ Username string }
		_ = json.Unmarshal(raw, &r)
		if err = store.Revoke(r.Username); err != nil {
			return nil, err
		}
	}
	return result, nil
}
func ReadRequest(reader io.Reader) (json.RawMessage, error) {
	raw, err := io.ReadAll(io.LimitReader(reader, 128*1024+1))
	if err != nil {
		return nil, err
	}
	if len(raw) > 128*1024 {
		return nil, errors.New("request_too_large")
	}
	if len(raw) == 0 {
		raw = []byte("{}")
	}
	return raw, nil
}
