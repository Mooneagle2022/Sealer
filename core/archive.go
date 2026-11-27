package main

import (
	"archive/tar"
	"bufio"
	"bytes"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path"
	"path/filepath"
	"strings"
	"time"

	"filippo.io/age"
	"github.com/drand/tlock"
)

type sourceEntry struct {
	path string
	id   entryID
	dir  bool
	hash [sha256.Size]byte
	zone []byte
}

const zonePAXKey = "SEALER.zone-identifier"

func (op *operation) seal(input, output string, until time.Time, recoveryKey string, remove bool) error {
	source, target, err := sealPaths(input, output)
	if err != nil {
		return err
	}
	round, err := roundAtOrAfter(until)
	if err != nil {
		return err
	}
	n, err := newQuicknet("")
	if err != nil {
		return err
	}
	recipients := []age.Recipient{tlock.NewRecipient(n, round)}
	if recoveryKey != "" {
		recipient, err := age.ParseX25519Recipient(recoveryKey)
		if err != nil {
			return fmt.Errorf("托管方公钥无效: %w", err)
		}
		recipients = append(recipients, recipient)
	}
	op.send("progress", "正在核验 Quicknet 和解锁时间", "", "")
	if err := n.checkFuture(round); err != nil {
		return err
	}
	temporary, err := createExclusive(filepath.Join(filepath.Dir(target), ".sealer-"+rand.Text()+".partial"), nil)
	if err != nil {
		return err
	}
	committed := false
	defer func() {
		if !committed {
			if err := deleteOpened(temporary); err != nil {
				op.send("warning", "无法清理临时加密包: "+err.Error(), temporary.Name(), "")
			}
		}
		temporary.Close()
	}()
	op.send("progress", "正在打包和加密", "", "")
	digest := sha256.New()
	encrypted, err := age.Encrypt(io.MultiWriter(temporary, digest), recipients...)
	if err != nil {
		return err
	}
	archive := tar.NewWriter(encrypted)
	entries, err := archiveSource(source, archive)
	// A failed input read remains fatal even if both output writers close successfully.
	if err != nil {
		return err
	}
	if err := archive.Close(); err != nil {
		return err
	}
	if err := encrypted.Close(); err != nil {
		return err
	}
	if err := temporary.Sync(); err != nil {
		return err
	}
	if _, err := temporary.Seek(0, io.SeekStart); err != nil {
		return err
	}
	op.send("progress", "正在回读校验密文", "", "")
	storedHash, err := hashReader(temporary)
	if err != nil {
		return err
	}
	if !bytes.Equal(storedHash[:], digest.Sum(nil)) {
		return errors.New("密文回读校验失败")
	}
	if err := n.checkFuture(round); err != nil {
		return err
	}
	if err := renameOpened(temporary, target); err != nil {
		return fmt.Errorf("提交加密包失败: %w", err)
	}
	committed = true
	if err := temporary.Sync(); err != nil {
		return fmt.Errorf("加密包已重命名，但提交同步失败，已保留原件: %w", err)
	}
	if remove {
		op.send("progress", "加密包已保存，正在删除原件", "", "")
		op.removeSources(entries)
	}
	op.send("sealed", "封存成功", target, roundTime(round).Format(time.RFC3339))
	return nil
}

func sealPaths(input, output string) (string, string, error) {
	source, err := filepath.Abs(input)
	if err != nil {
		return "", "", err
	}
	target, err := filepath.Abs(output)
	if err != nil {
		return "", "", err
	}
	source, err = canonicalLeaf(source)
	if err != nil {
		return "", "", err
	}
	target, err = canonicalLeaf(target)
	if err != nil {
		return "", "", err
	}
	relative, err := filepath.Rel(source, target)
	if err == nil && relative != ".." && !strings.HasPrefix(relative, ".."+string(filepath.Separator)) {
		return "", "", errors.New("请选择原件目录以外的加密包路径")
	}
	if _, err := os.Lstat(target); !errors.Is(err, os.ErrNotExist) {
		if err == nil {
			err = os.ErrExist
		}
		return "", "", fmt.Errorf("无法使用加密包目标路径: %w", err)
	}
	return source, target, nil
}

func canonicalLeaf(location string) (string, error) {
	parent, err := filepath.EvalSymlinks(filepath.Dir(location))
	if err != nil {
		return "", err
	}
	name := filepath.Base(location)
	if _, err := safeArchivePath(name); err != nil {
		return "", err
	}
	return filepath.Join(parent, name), nil
}

func archiveSource(source string, archive *tar.Writer) ([]sourceEntry, error) {
	parent := filepath.Dir(source)
	var entries []sourceEntry
	err := filepath.WalkDir(source, func(location string, _ os.DirEntry, walkErr error) error {
		if walkErr != nil {
			return walkErr
		}
		entry, err := writeEntry(parent, location, archive)
		if err != nil {
			return fmt.Errorf("打包 %s: %w", location, err)
		}
		entries = append(entries, entry)
		return nil
	})
	return entries, err
}

func writeEntry(parent, location string, archive *tar.Writer) (sourceEntry, error) {
	var entry sourceEntry
	file, identityInfo, err := sourceHandle(location, false)
	if err != nil {
		return entry, err
	}
	defer file.Close()
	info, err := file.Stat()
	if err != nil {
		return entry, err
	}
	if !info.Mode().IsRegular() && !info.IsDir() {
		return entry, errors.New("仅支持普通文件和目录")
	}
	relative, err := filepath.Rel(parent, location)
	if err != nil {
		return entry, err
	}
	name := filepath.ToSlash(relative)
	if _, err := safeArchivePath(name); err != nil {
		return entry, err
	}
	header, err := tar.FileInfoHeader(info, "")
	if err != nil {
		return entry, err
	}
	header.Name = name
	entry = sourceEntry{path: location, id: identity(identityInfo), dir: info.IsDir()}
	stream, err := sourceZoneStream(file)
	if err != nil {
		return entry, err
	}
	if stream != nil {
		defer stream.Close()
		entry.zone, err = readZoneStream(stream)
		if err != nil {
			return entry, err
		}
		header.PAXRecords = map[string]string{zonePAXKey: "base64:" + base64.StdEncoding.EncodeToString(entry.zone)}
	}
	if err := archive.WriteHeader(header); err != nil {
		return entry, err
	}
	if entry.dir {
		return entry, nil
	}
	digest := sha256.New()
	written, err := io.Copy(io.MultiWriter(archive, digest), file)
	if err != nil {
		return entry, err
	}
	if written != info.Size() {
		return entry, errors.New("文件大小在加密过程中发生变化")
	}
	copy(entry.hash[:], digest.Sum(nil))
	return entry, nil
}

func (op *operation) removeSources(entries []sourceEntry) {
	for i := len(entries) - 1; i >= 0; i-- {
		entry := entries[i]
		if err := removeSource(entry); err != nil {
			op.send("warning", err.Error(), entry.path, "")
		}
	}
}

func removeSource(entry sourceEntry) error {
	file, info, err := sourceHandle(entry.path, true)
	if err != nil {
		return err
	}
	defer file.Close()
	if identity(info) != entry.id {
		return errors.New("原路径上的文件或目录已被替换，已保留")
	}
	stream, err := sourceZoneStream(file)
	if err != nil {
		return err
	}
	if (stream != nil) != (entry.zone != nil) {
		if stream != nil {
			stream.Close()
		}
		return errors.New("文件来源标记在封存后发生变化，已保留")
	}
	if stream != nil {
		defer stream.Close()
		zone, err := readZoneStream(stream)
		if err != nil {
			return err
		}
		if !bytes.Equal(zone, entry.zone) {
			return errors.New("文件来源标记在封存后发生变化，已保留")
		}
	}
	if !entry.dir {
		digest, err := hashReader(file)
		if err != nil {
			return err
		}
		if digest != entry.hash {
			return errors.New("文件内容在封存后发生变化，已保留")
		}
	}
	if err := deleteOpened(file); err != nil {
		return err
	}
	return file.Close()
}

func hashReader(reader io.Reader) ([sha256.Size]byte, error) {
	var result [sha256.Size]byte
	digest := sha256.New()
	if _, err := io.Copy(digest, reader); err != nil {
		return result, err
	}
	copy(result[:], digest.Sum(nil))
	return result, nil
}

func (op *operation) restore(input, destination, beaconPath, identityPath, saveBeacon string) error {
	n, err := newQuicknet(beaconPath)
	if err != nil {
		return err
	}
	var decryptor age.Identity = tlock.NewIdentity(n, false)
	if identityPath != "" {
		decryptor, err = readRecoveryIdentity(identityPath)
		if err != nil {
			return err
		}
	}
	source, err := os.Open(input)
	if err != nil {
		return err
	}
	defer source.Close()
	op.send("progress", "正在验证解锁条件", "", "")
	decrypted, err := age.Decrypt(bufio.NewReader(source), decryptor)
	if err != nil {
		if n.fetchErr != nil {
			return n.fetchErr
		}
		return fmt.Errorf("解锁失败: %w", err)
	}
	destination, err = filepath.Abs(destination)
	if err != nil {
		return err
	}
	destination, err = filepath.EvalSymlinks(destination)
	if err != nil {
		return err
	}
	staging, err := os.MkdirTemp(destination, ".sealer-restore-")
	if err != nil {
		return err
	}
	defer func() {
		if err := os.RemoveAll(staging); err != nil {
			op.send("warning", "无法清理恢复临时目录: "+err.Error(), staging, "")
		}
	}()
	op.send("progress", "正在验证并恢复文件", "", "")
	name, err := extractArchive(decrypted, staging)
	if err != nil {
		return err
	}
	target := filepath.Join(destination, name)
	if err := moveNew(filepath.Join(staging, name), target); err != nil {
		return fmt.Errorf("无法提交恢复结果，目标可能已经存在: %w", err)
	}
	if saveBeacon != "" && n.used != nil {
		if err := writeBeacon(saveBeacon, *n.used); err != nil {
			op.send("warning", "文件已恢复，保存信标失败: "+err.Error(), saveBeacon, "")
		}
	}
	op.send("restored", "恢复成功", target, "")
	return nil
}

func extractArchive(decrypted io.Reader, staging string) (string, error) {
	root, err := os.OpenRoot(staging)
	if err != nil {
		return "", err
	}
	defer root.Close()
	archive := tar.NewReader(decrypted)
	var rootName string
	for {
		header, err := archive.Next()
		if err == io.EOF {
			break
		}
		if err != nil {
			return "", err
		}
		name, err := safeArchivePath(strings.TrimSuffix(header.Name, "/"))
		if err != nil {
			return "", err
		}
		first, _, nested := strings.Cut(name, "/")
		if rootName == "" && !nested {
			rootName = first
		}
		if first != rootName {
			return "", errors.New("加密包应包含一个顶层文件或目录")
		}
		location := filepath.FromSlash(name)
		switch header.Typeflag {
		case tar.TypeDir:
			err = root.Mkdir(location, 0700)
		case tar.TypeReg:
			err = extractFile(root, location, archive)
		default:
			err = errors.New("加密包包含不支持的文件类型")
		}
		if err != nil {
			return "", fmt.Errorf("恢复 %s: %w", name, err)
		}
		if encoded, tagged := header.PAXRecords[zonePAXKey]; tagged {
			if err := extractZone(root, location, encoded); err != nil {
				return "", fmt.Errorf("无法恢复 %s 的 Zone.Identifier 来源标记: %w", name, err)
			}
		}
	}
	if rootName == "" {
		return "", errors.New("加密包为空")
	}
	// Read through the final age chunk before publishing any recovered files.
	if _, err := io.Copy(io.Discard, decrypted); err != nil {
		return "", fmt.Errorf("密文完整性验证失败: %w", err)
	}
	return rootName, nil
}

func extractFile(root *os.Root, name string, source io.Reader) error {
	file, err := root.OpenFile(name, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		return err
	}
	_, copyErr := io.Copy(file, source)
	return errors.Join(copyErr, file.Close())
}

func extractZone(root *os.Root, name, record string) error {
	encoded, ok := strings.CutPrefix(record, "base64:")
	if !ok || len(encoded) > base64.StdEncoding.EncodedLen(maxZoneBytes) {
		return errors.New("加密包中的 Zone.Identifier 数据无效")
	}
	zone, err := base64.StdEncoding.DecodeString(encoded)
	if err != nil || len(zone) > maxZoneBytes {
		return errors.New("加密包中的 Zone.Identifier 数据无效")
	}
	file, err := root.Open(name)
	if err != nil {
		return err
	}
	defer file.Close()
	return restoreZoneStream(file, zone)
}

func safeArchivePath(name string) (string, error) {
	if name == "" || path.Clean(name) != name || !filepath.IsLocal(filepath.FromSlash(name)) ||
		strings.ContainsAny(name, `\:<>"|?*`) {
		return "", fmt.Errorf("无效的归档路径 %q", name)
	}
	for _, part := range strings.Split(name, "/") {
		if part == "." || part == ".." || strings.HasSuffix(part, ".") || strings.HasSuffix(part, " ") ||
			strings.ContainsFunc(part, func(r rune) bool { return r < 32 }) {
			return "", fmt.Errorf("无效的归档路径 %q", name)
		}
	}
	return name, nil
}

func writeBeacon(location string, b beaconDocument) error {
	abs, err := filepath.Abs(location)
	if err != nil {
		return err
	}
	file, err := os.CreateTemp(filepath.Dir(abs), ".sealer-beacon-*.partial")
	if err != nil {
		return err
	}
	defer os.Remove(file.Name())
	defer file.Close()
	if err := json.NewEncoder(file).Encode(b); err != nil {
		return err
	}
	if err := file.Sync(); err != nil {
		return err
	}
	if err := file.Close(); err != nil {
		return err
	}
	return moveNew(file.Name(), abs)
}
