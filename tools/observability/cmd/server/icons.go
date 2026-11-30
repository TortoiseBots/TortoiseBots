package main

import (
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

// maxIconBytes caps one downloaded icon. The CDN's medium icons are a few KiB;
// an error page or a redirect target must not end up cached as an icon.
const maxIconBytes = 256 << 10

// defaultIconCacheDir keeps the cache in the user's own cache directory. A
// shared os.TempDir() folder is writable by other accounts on the machine,
// which would let them plant or replace entries the daemon serves.
func defaultIconCacheDir() string {
	if base, err := os.UserCacheDir(); err == nil && base != "" {
		return filepath.Join(base, "tortoise-observability", "icons")
	}
	return filepath.Join(os.TempDir(), "tortoise_icons")
}

// iconHandler serves /static/icons/<name>, caching each icon on disk once.
// fallback answers requests that have no cached icon (the embedded assets).
func iconHandler(cacheDir string, fallback http.Handler) http.HandlerFunc {
	return iconHandlerWith(cacheDir, fetchIcon, fallback)
}

func iconHandlerWith(cacheDir string, fetch func(string) ([]byte, error), fallback http.Handler) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		name := filepath.Base(strings.TrimPrefix(r.URL.Path, "/static/icons/"))
		if name == "" || name == "." || name == "/" {
			http.NotFound(w, r)
			return
		}
		rawName := strings.TrimSuffix(name, filepath.Ext(name))
		if rawName == "" || rawName == "." || rawName == ".." {
			http.NotFound(w, r)
			return
		}
		if _, ok := cachedIconFile(cacheDir, rawName); !ok {
			if data, err := fetch(rawName); err == nil && len(data) > 0 {
				_ = storeIcon(cacheDir, rawName, data)
			}
		}
		if targetFile, ok := cachedIconFile(cacheDir, rawName); ok {
			w.Header().Set("Cache-Control", "public, max-age=31536000, immutable")
			http.ServeFile(w, r, targetFile)
			return
		}
		fallback.ServeHTTP(w, r)
	}
}

// cachedIconFile returns the cached file for name only when it is a regular
// file. Lstat is deliberate: Stat would follow a symlink planted in the cache
// and serve whatever file it points at.
func cachedIconFile(dir, name string) (string, bool) {
	file := filepath.Join(dir, name+".jpg")
	info, err := os.Lstat(file)
	if err != nil || !info.Mode().IsRegular() {
		return "", false
	}
	return file, true
}

// storeIcon writes an icon atomically: a temp file in the cache directory,
// then a rename over the entry. A rename replaces a planted symlink instead of
// writing through it.
func storeIcon(dir, name string, data []byte) error {
	tmp, err := os.CreateTemp(dir, ".icon-*.tmp")
	if err != nil {
		return err
	}
	tmpName := tmp.Name()
	cleanup := func() {
		_ = tmp.Close()
		_ = os.Remove(tmpName)
	}
	if _, err := tmp.Write(data); err != nil {
		cleanup()
		return err
	}
	if err := tmp.Chmod(0o644); err != nil {
		cleanup()
		return err
	}
	if err := tmp.Close(); err != nil {
		_ = os.Remove(tmpName)
		return err
	}
	if err := os.Rename(tmpName, filepath.Join(dir, name+".jpg")); err != nil {
		_ = os.Remove(tmpName)
		return err
	}
	return nil
}

func fetchIcon(rawName string) ([]byte, error) {
	client := &http.Client{Timeout: 8 * time.Second}
	resp, err := client.Get(fmt.Sprintf("https://wow.zamimg.com/images/wow/icons/medium/%s.jpg", strings.ToLower(rawName)))
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("icon CDN answered %s", resp.Status)
	}
	return readIconBody(resp.Body)
}

func readIconBody(r io.Reader) ([]byte, error) {
	data, err := io.ReadAll(io.LimitReader(r, maxIconBytes+1))
	if err != nil {
		return nil, err
	}
	if len(data) == 0 {
		return nil, fmt.Errorf("icon CDN sent no data")
	}
	if len(data) > maxIconBytes {
		return nil, fmt.Errorf("icon larger than %d bytes", maxIconBytes)
	}
	return data, nil
}
