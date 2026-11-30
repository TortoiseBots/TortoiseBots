package main

import (
	"bytes"
	"errors"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestIconCacheServesAndStores pins the caching contract: a request with no
// cached icon fetches once, answers the bytes, and the next request is served
// from the private cache file without touching the network.
func TestIconCacheServesAndStores(t *testing.T) {
	dir := t.TempDir()
	fetches := 0
	fetch := func(name string) ([]byte, error) {
		fetches++
		if name != "spell_fireball" {
			t.Errorf("fetched %q", name)
		}
		return []byte("JPEGDATA"), nil
	}
	h := iconHandlerWith(dir, fetch, http.NotFoundHandler())

	for i := range 2 {
		rec := httptest.NewRecorder()
		h(rec, httptest.NewRequest(http.MethodGet, "/static/icons/spell_fireball", nil))
		if rec.Code != http.StatusOK || rec.Body.String() != "JPEGDATA" {
			t.Fatalf("request %d: code %d, body %q", i, rec.Code, rec.Body.String())
		}
	}
	if fetches != 1 {
		t.Errorf("fetched %d times, want 1 (second request served from the cache)", fetches)
	}
	info, err := os.Lstat(filepath.Join(dir, "spell_fireball.jpg"))
	if err != nil {
		t.Fatal(err)
	}
	if !info.Mode().IsRegular() || info.Mode().Perm() != 0o644 {
		t.Errorf("cache entry mode = %v, want a regular 0644 file", info.Mode())
	}
	entries, err := os.ReadDir(dir)
	if err != nil {
		t.Fatal(err)
	}
	if len(entries) != 1 {
		t.Errorf("cache dir holds %d entries, want only the icon (a temp file was left behind)", len(entries))
	}
}

// TestIconCacheRefusesSymlink pins that a symlink planted in the cache is
// never served and never written through: the daemon must not hand out or
// overwrite a file it did not create.
func TestIconCacheRefusesSymlink(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("symlinks need extra privileges on Windows")
	}
	dir := t.TempDir()
	secret := filepath.Join(t.TempDir(), "secret.txt")
	if err := os.WriteFile(secret, []byte("SECRET"), 0o600); err != nil {
		t.Fatal(err)
	}
	entry := filepath.Join(dir, "spell_fireball.jpg")
	if err := os.Symlink(secret, entry); err != nil {
		t.Fatal(err)
	}

	// A failed fetch must not fall back to serving the symlink's target.
	h := iconHandlerWith(dir, func(string) ([]byte, error) { return nil, errors.New("offline") }, http.NotFoundHandler())
	rec := httptest.NewRecorder()
	h(rec, httptest.NewRequest(http.MethodGet, "/static/icons/spell_fireball", nil))
	if strings.Contains(rec.Body.String(), "SECRET") {
		t.Fatal("served the symlink's target")
	}

	// A successful fetch replaces the symlink with a regular file; the target stays untouched.
	h = iconHandlerWith(dir, func(string) ([]byte, error) { return []byte("JPEGDATA"), nil }, http.NotFoundHandler())
	rec = httptest.NewRecorder()
	h(rec, httptest.NewRequest(http.MethodGet, "/static/icons/spell_fireball", nil))
	if rec.Body.String() != "JPEGDATA" {
		t.Fatalf("body %q, want the fetched icon", rec.Body.String())
	}
	if info, err := os.Lstat(entry); err != nil || !info.Mode().IsRegular() {
		t.Fatalf("cache entry is still a symlink: %v", err)
	}
	if data, err := os.ReadFile(secret); err != nil || string(data) != "SECRET" {
		t.Fatalf("symlink target changed: %q, %v", data, err)
	}
}

func TestReadIconBodyCap(t *testing.T) {
	if _, err := readIconBody(bytes.NewReader(make([]byte, maxIconBytes+1))); err == nil {
		t.Error("accepted a body over the cap")
	}
	if data, err := readIconBody(bytes.NewReader(make([]byte, maxIconBytes))); err != nil || len(data) != maxIconBytes {
		t.Errorf("rejected a body at the cap: %d bytes, %v", len(data), err)
	}
	if _, err := readIconBody(bytes.NewReader(nil)); err == nil {
		t.Error("accepted an empty body")
	}
}

func TestDefaultIconCacheDir(t *testing.T) {
	if cache, err := os.UserCacheDir(); err == nil {
		want := filepath.Join(cache, "tortoise-observability", "icons")
		if got := defaultIconCacheDir(); got != want {
			t.Errorf("defaultIconCacheDir() = %q, want %q", got, want)
		}
	}
	if runtime.GOOS == "windows" {
		return
	}
	t.Setenv("XDG_CACHE_HOME", "")
	t.Setenv("HOME", "")
	if got, want := defaultIconCacheDir(), filepath.Join(os.TempDir(), "tortoise_icons"); got != want {
		t.Errorf("without a home directory defaultIconCacheDir() = %q, want %q", got, want)
	}
}
