package main

import (
	"archive/tar"
	"bytes"
	"errors"
	"os"
	"path/filepath"
	"testing"
	"time"

	"filippo.io/age"
	"golang.org/x/sys/windows"
)

func TestArchivePaths(t *testing.T) {
	for _, name := range []string{"../outside", "folder/../../outside", "/absolute", "root/C:stream",
		"root/NUL.txt", "root/sub.", "root/sub ", "root\\external", "root//file"} {
		if _, err := safeArchivePath(name); err == nil {
			t.Errorf("accepted unsafe archive path %q", name)
		}
	}
	if _, err := safeArchivePath("文档/例子.txt"); err != nil {
		t.Fatal(err)
	}
}

func TestChangedSourceIsKept(t *testing.T) {
	source := filepath.Join(t.TempDir(), "example.txt")
	if err := os.WriteFile(source, []byte("before"), 0600); err != nil {
		t.Fatal(err)
	}
	archive := tar.NewWriter(&bytes.Buffer{})
	entry, err := writeEntry(filepath.Dir(source), source, archive)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(source, []byte("edited"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := removeSource(entry); err == nil {
		t.Fatal("changed source was accepted for deletion")
	}
	data, err := os.ReadFile(source)
	if err != nil || string(data) != "edited" {
		t.Fatalf("changed source was not preserved: %q, %v", data, err)
	}
}

func TestZoneIdentifierRoundTrip(t *testing.T) {
	for _, tc := range []struct {
		name string
		dir  bool
		mark []byte
	}{
		{"file", false, []byte("[ZoneTransfer]\r\nZoneId=3\r\n")},
		{"directory", true, []byte("[ZoneTransfer]\r\nZoneId=3\r\n")},
		{"empty", false, []byte{}},
	} {
		t.Run(tc.name, func(t *testing.T) {
			source := filepath.Join(t.TempDir(), "示例.mp4")
			content := []byte("sample video data")
			var err error
			if tc.dir {
				err = os.Mkdir(source, 0700)
			} else {
				err = os.WriteFile(source, content, 0600)
			}
			if err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(source+zoneStreamName, tc.mark, 0600); err != nil {
				t.Fatal(err)
			}
			var packed bytes.Buffer
			writer := tar.NewWriter(&packed)
			entry, err := writeEntry(filepath.Dir(source), source, writer)
			if err != nil {
				t.Fatal(err)
			}
			if err := writer.Close(); err != nil {
				t.Fatal(err)
			}
			staging := t.TempDir()
			name, err := extractArchive(&packed, staging)
			if err != nil {
				t.Fatal(err)
			}
			restored := filepath.Join(staging, name)
			mark, err := os.ReadFile(restored + zoneStreamName)
			if err != nil || !bytes.Equal(mark, tc.mark) {
				t.Fatalf("restored source mark differs: %q, %v", mark, err)
			}
			if !tc.dir {
				got, err := os.ReadFile(restored)
				if err != nil || !bytes.Equal(got, content) {
					t.Fatalf("restored file differs: %q, %v", got, err)
				}
			}
			if err := os.WriteFile(source+zoneStreamName, []byte("changed mark"), 0600); err != nil {
				t.Fatal(err)
			}
			if err := removeSource(entry); err == nil {
				t.Fatal("source with changed Zone.Identifier was accepted for deletion")
			}
			if err := os.WriteFile(source+zoneStreamName, tc.mark, 0600); err != nil {
				t.Fatal(err)
			}
			if err := removeSource(entry); err != nil {
				t.Fatal(err)
			}
			if _, err := os.Stat(source); !errors.Is(err, os.ErrNotExist) {
				t.Fatalf("source should have been removed: %v", err)
			}
		})
	}
}

func TestUnknownStreamIsRejected(t *testing.T) {
	source := filepath.Join(t.TempDir(), "sample.mp4")
	if err := os.WriteFile(source, []byte("sample"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(source+":additional:$DATA", []byte("other data"), 0600); err != nil {
		t.Fatal(err)
	}
	writer := tar.NewWriter(&bytes.Buffer{})
	if _, err := writeEntry(filepath.Dir(source), source, writer); err == nil {
		t.Fatal("source with unsupported stream was accepted")
	}
}

func TestRoundNeverRoundsDown(t *testing.T) {
	start := roundTime(50)
	for _, tc := range []struct {
		offset time.Duration
		round  uint64
	}{{0, 50}, {time.Nanosecond, 51}, {2 * time.Second, 51}, {3 * time.Second, 51}} {
		got, err := roundAtOrAfter(start.Add(tc.offset))
		if err != nil || got != tc.round {
			t.Errorf("offset %s: got round %d, want %d (%v)", tc.offset, got, tc.round, err)
		}
	}
}

func TestPrivateKeyPermissionsAndNoOverwrite(t *testing.T) {
	path := filepath.Join(t.TempDir(), "托管.agekey")
	pub, err := generateRecoveryIdentity(path)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := generateRecoveryIdentity(path); !errors.Is(err, os.ErrExist) {
		t.Fatalf("expected existing key to be preserved, got %v", err)
	}
	key, err := readRecoveryIdentity(path)
	if err != nil || key.(*age.X25519Identity).Recipient().String() != pub {
		t.Fatalf("could not read original identity: %v", err)
	}
	sd, err := windows.GetNamedSecurityInfo(path, windows.SE_FILE_OBJECT, windows.DACL_SECURITY_INFORMATION)
	if err != nil {
		t.Fatal(err)
	}
	user, err := windows.GetCurrentProcessToken().GetTokenUser()
	if err != nil {
		t.Fatal(err)
	}
	want, err := windows.SecurityDescriptorFromString("D:P(A;;FA;;;" + user.User.Sid.String() + ")")
	if err != nil || want.String() != sd.String() {
		t.Fatalf("unexpected key DACL %q (%v)", sd.String(), err)
	}
}

func TestRenameOpenedPreservesVerifiedFile(t *testing.T) {
	dir := t.TempDir()
	temp := filepath.Join(dir, "temporary")
	file, err := createExclusive(temp, nil)
	if err != nil {
		t.Fatal(err)
	}
	defer file.Close()
	data := []byte("verified content")
	if _, err := file.Write(data); err != nil {
		t.Fatal(err)
	}
	if err := file.Sync(); err != nil {
		t.Fatal(err)
	}
	want := make([]byte, len(data))
	if _, err := file.ReadAt(want, 0); err != nil || !bytes.Equal(want, data) {
		t.Fatalf("readback mismatch: %v", err)
	}
	target := filepath.Join(dir, "测试.sealer")
	if err := os.WriteFile(target, []byte("existing"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := renameOpened(file, target); err == nil {
		t.Fatal("existing destination accepted")
	}
	if got, err := os.ReadFile(target); err != nil || string(got) != "existing" {
		t.Fatalf("existing destination changed: %v", err)
	}
	target = filepath.Join(dir, "成功.sealer")
	if err := renameOpened(file, target); err != nil {
		t.Fatal(err)
	}
	if err := file.Sync(); err != nil {
		t.Fatal(err)
	}
	other, err := os.OpenFile(target, os.O_WRONLY, 0)
	if err == nil {
		other.Close()
		t.Fatal("committed file allowed a concurrent writer")
	}
	if !errors.Is(err, windows.ERROR_SHARING_VIOLATION) {
		t.Fatal(err)
	}
	if err := file.Close(); err != nil {
		t.Fatal(err)
	}
	got, err := os.ReadFile(target)
	if err != nil || !bytes.Equal(got, want) {
		t.Fatalf("published content differs from readback: %v", err)
	}
}
