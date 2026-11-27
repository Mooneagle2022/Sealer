package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"unsafe"

	"golang.org/x/sys/windows"
)

type entryID struct {
	volume, high, low uint32
}

const (
	zoneStreamName = ":Zone.Identifier:$DATA"
	maxZoneBytes   = 64 * 1024
)

// Keep the file exclusive until its caller has finished publishing it.
func createExclusive(path string, security *windows.SecurityAttributes) (*os.File, error) {
	name, err := windows.UTF16PtrFromString(winPath(path))
	if err != nil {
		return nil, err
	}
	handle, err := windows.CreateFile(name, windows.GENERIC_READ|windows.GENERIC_WRITE|windows.DELETE,
		0, security, windows.CREATE_NEW, windows.FILE_ATTRIBUTE_NORMAL, 0)
	if err != nil {
		return nil, &os.PathError{Op: "CreateFile", Path: path, Err: err}
	}
	return os.NewFile(uintptr(handle), path), nil
}

func createPrivateKeyFile(path string) (*os.File, error) {
	abs, err := filepath.Abs(path)
	if err != nil {
		return nil, err
	}
	if _, err := safeArchivePath(filepath.Base(abs)); err != nil {
		return nil, err
	}
	user, err := windows.GetCurrentProcessToken().GetTokenUser()
	if err != nil {
		return nil, err
	}
	sid := user.User.Sid.String()
	descriptor, err := windows.SecurityDescriptorFromString("O:" + sid + "D:P(A;;FA;;;" + sid + ")")
	if err != nil {
		return nil, err
	}
	attributes := windows.SecurityAttributes{SecurityDescriptor: descriptor}
	attributes.Length = uint32(unsafe.Sizeof(attributes))
	file, err := createExclusive(abs, &attributes)
	if err != nil {
		return nil, err
	}
	// Some filesystems silently ignore creation ACLs. Check the actual descriptor
	// on the same handle before writing any private key material.
	actual, err := windows.GetSecurityInfo(windows.Handle(file.Fd()), windows.SE_FILE_OBJECT,
		windows.OWNER_SECURITY_INFORMATION|windows.DACL_SECURITY_INFORMATION)
	if err == nil {
		want := descriptor.String()
		if want == "" || actual.String() != want {
			err = errors.New("文件系统未应用仅当前用户可访问的私钥权限")
		}
	}
	if err != nil {
		return nil, errors.Join(err, deleteOpened(file), file.Close())
	}
	return file, nil
}

func renameOpened(file *os.File, target string) error {
	name, err := windows.UTF16FromString(winPath(target))
	if err != nil {
		return err
	}
	// FILE_RENAME_INFO has a native-width handle and a variable UTF-16 tail.
	// Zero flags leave ReplaceIfExists disabled.
	var layout struct {
		flags  uint32
		root   windows.Handle
		length uint32
		name   uint16
	}
	offset := int(unsafe.Offsetof(layout.name))
	buf := make([]byte, offset+2*len(name))
	binary.LittleEndian.PutUint32(buf[unsafe.Offsetof(layout.length):], uint32(2*(len(name)-1)))
	for i, c := range name {
		binary.LittleEndian.PutUint16(buf[offset+2*i:], c)
	}
	return windows.SetFileInformationByHandle(windows.Handle(file.Fd()), windows.FileRenameInfo, &buf[0], uint32(len(buf)))
}

func sourceHandle(path string, deleting bool) (*os.File, windows.ByHandleFileInformation, error) {
	var info windows.ByHandleFileInformation
	name, err := windows.UTF16PtrFromString(winPath(path))
	if err != nil {
		return nil, info, err
	}
	access := uint32(windows.GENERIC_READ)
	if deleting {
		access |= windows.DELETE
	}
	handle, err := windows.CreateFile(name, access, windows.FILE_SHARE_READ, nil, windows.OPEN_EXISTING,
		windows.FILE_FLAG_BACKUP_SEMANTICS|windows.FILE_FLAG_OPEN_REPARSE_POINT, 0)
	if err != nil {
		return nil, info, err
	}
	file := os.NewFile(uintptr(handle), path)
	if err := windows.GetFileInformationByHandle(handle, &info); err != nil {
		file.Close()
		return nil, info, err
	}
	switch {
	case info.FileAttributes&windows.FILE_ATTRIBUTE_REPARSE_POINT != 0:
		err = errors.New("不支持符号链接、目录联接或重解析点")
	case info.FileAttributes&windows.FILE_ATTRIBUTE_DIRECTORY == 0 && info.NumberOfLinks != 1:
		err = errors.New("不支持有多个硬链接的文件")
	}
	if err != nil {
		file.Close()
		return nil, info, err
	}
	return file, info, nil
}

func sourceZoneStream(file *os.File) (*os.File, error) {
	// FileStreamInfo output must be aligned on an eight-byte boundary.
	var storage [512]uint64
	buffer := unsafe.Slice((*byte)(unsafe.Pointer(&storage[0])), int(unsafe.Sizeof(storage)))
	err := windows.GetFileInformationByHandleEx(windows.Handle(file.Fd()), windows.FileStreamInfo, &buffer[0], uint32(len(buffer)))
	if errors.Is(err, windows.ERROR_HANDLE_EOF) || errors.Is(err, windows.ERROR_INVALID_PARAMETER) ||
		errors.Is(err, windows.ERROR_NOT_SUPPORTED) || errors.Is(err, windows.ERROR_INVALID_FUNCTION) {
		return nil, nil
	}
	if err != nil {
		return nil, fmt.Errorf("无法检查文件的数据流: %w", err)
	}
	// FILE_STREAM_INFO has a 24-byte fixed header followed by a UTF-16 name.
	const header = 24
	hasZone := false
	for len(buffer) >= header {
		next := int(binary.LittleEndian.Uint32(buffer[:4]))
		size := int(binary.LittleEndian.Uint32(buffer[4:8]))
		if size == 0 && next == 0 {
			break
		}
		if size%2 != 0 || size > len(buffer)-header ||
			(next != 0 && (next < header+size || next > len(buffer)-header)) {
			return nil, errors.New("NTFS 数据流列表无效")
		}
		name := make([]uint16, size/2)
		for i := range name {
			name[i] = binary.LittleEndian.Uint16(buffer[header+2*i:])
		}
		stream := windows.UTF16ToString(name)
		switch {
		case stream == "::$DATA":
		case strings.EqualFold(stream, zoneStreamName):
			hasZone = true
		default:
			return nil, fmt.Errorf("文件包含不支持的 NTFS 数据流 %q", stream)
		}
		if next == 0 {
			break
		}
		buffer = buffer[next:]
	}
	if !hasZone {
		return nil, nil
	}
	return openZoneStream(file, windows.FILE_GENERIC_READ, windows.FILE_OPEN)
}

func openZoneStream(file *os.File, access, disposition uint32) (*os.File, error) {
	name, err := windows.NewNTUnicodeString(zoneStreamName)
	if err != nil {
		return nil, err
	}
	// Open the fixed stream on the existing file handle rather than resolving its path again.
	attrs := windows.OBJECT_ATTRIBUTES{
		RootDirectory: windows.Handle(file.Fd()),
		ObjectName:    name,
		Attributes:    windows.OBJ_CASE_INSENSITIVE,
	}
	attrs.Length = uint32(unsafe.Sizeof(attrs))
	var handle windows.Handle
	if err := windows.NtCreateFile(&handle, access, &attrs, &windows.IO_STATUS_BLOCK{}, nil,
		windows.FILE_ATTRIBUTE_NORMAL, windows.FILE_SHARE_READ|windows.FILE_SHARE_DELETE, disposition,
		windows.FILE_SYNCHRONOUS_IO_NONALERT|windows.FILE_OPEN_REPARSE_POINT, 0, 0); err != nil {
		return nil, err
	}
	return os.NewFile(uintptr(handle), file.Name()+zoneStreamName), nil
}

func readZoneStream(stream *os.File) ([]byte, error) {
	data, err := io.ReadAll(io.LimitReader(stream, maxZoneBytes+1))
	if err != nil {
		return nil, err
	}
	if len(data) > maxZoneBytes {
		return nil, errors.New("Zone.Identifier 来源标记超过 64 KiB")
	}
	return data, nil
}

func restoreZoneStream(file *os.File, data []byte) error {
	stream, err := openZoneStream(file, windows.FILE_GENERIC_WRITE, windows.FILE_CREATE)
	if err != nil {
		return err
	}
	_, writeErr := stream.Write(data)
	return errors.Join(writeErr, stream.Close())
}

func identity(info windows.ByHandleFileInformation) entryID {
	return entryID{info.VolumeSerialNumber, info.FileIndexHigh, info.FileIndexLow}
}

func deleteOpened(file *os.File) error {
	disposition := byte(1)
	return windows.SetFileInformationByHandle(windows.Handle(file.Fd()), windows.FileDispositionInfo, &disposition, 1)
}

func moveNew(from, to string) error {
	source, err := windows.UTF16PtrFromString(winPath(from))
	if err != nil {
		return err
	}
	target, err := windows.UTF16PtrFromString(winPath(to))
	if err != nil {
		return err
	}
	return windows.MoveFileEx(source, target, windows.MOVEFILE_WRITE_THROUGH)
}

func winPath(path string) string {
	path = filepath.Clean(path)
	if len(path) < 248 || len(path) >= 4 && path[:4] == `\\?\` {
		return path
	}
	if filepath.VolumeName(path) != "" && path[:2] == `\\` {
		return `\\?\UNC\` + path[2:]
	}
	return `\\?\` + path
}
