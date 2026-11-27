package main

import (
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"os"
	"strings"
	"time"

	"filippo.io/age"
)

type operation struct {
	encoder *json.Encoder
}

type event struct {
	Type          string              `json:"type"`
	Message       string              `json:"message"`
	Path          string              `json:"path,omitempty"`
	Unlock        string              `json:"unlock,omitempty"`
	BeaconFailure *beaconFailureEvent `json:"beaconFailure,omitempty"`
}

type beaconFailureEvent struct {
	Round  uint64 `json:"round"`
	Reason string `json:"reason"`
}

func (op *operation) send(kind, message, path, unlock string) {
	op.writeEvent(event{Type: kind, Message: message, Path: path, Unlock: unlock})
}

func (op *operation) reportError(err error) {
	output := event{Type: "error", Message: err.Error()}
	var beacon *beaconFetchError
	if errors.As(err, &beacon) {
		output.Unlock = roundTime(beacon.round).Format(time.RFC3339)
		output.BeaconFailure = &beaconFailureEvent{Round: beacon.round, Reason: beacon.cause.Error()}
	}
	op.writeEvent(output)
}

func (op *operation) writeEvent(output event) {
	if os.Getenv("SEALER_LANGUAGE") == "en" {
		output.Message = englishMessages.Replace(output.Message)
		if output.BeaconFailure != nil {
			output.BeaconFailure.Reason = englishMessages.Replace(output.BeaconFailure.Reason)
		}
	}
	op.encoder.Encode(output)
}

func main() {
	op := &operation{encoder: json.NewEncoder(os.Stdout)}
	if err := op.run(os.Args[1:]); err != nil {
		op.reportError(err)
		os.Exit(1)
	}
}

func (op *operation) run(args []string) error {
	if len(args) == 0 {
		return errors.New("请选择 seal、restore 或 keygen 命令")
	}
	switch args[0] {
	case "seal":
		flags := flag.NewFlagSet("seal", flag.ContinueOnError)
		input := flags.String("input", "", "原文件或目录")
		output := flags.String("output", "", "输出加密包")
		until := flags.String("until", "", "RFC3339 格式的解锁时间")
		remove := flags.Bool("delete", false, "封存成功后删除原件")
		recovery := flags.String("recovery-recipient", "", "独立托管方的 age 公钥")
		if err := parseFlags(flags, args[1:], input, output, until); err != nil {
			return err
		}
		at, err := time.Parse(time.RFC3339, *until)
		if err != nil {
			return fmt.Errorf("无效的解锁时间: %w", err)
		}
		return op.seal(*input, *output, at, strings.TrimSpace(*recovery), *remove)

	case "restore":
		flags := flag.NewFlagSet("restore", flag.ContinueOnError)
		input := flags.String("input", "", "加密包")
		output := flags.String("output", "", "恢复到现有目录")
		beacon := flags.String("beacon", "", "用于离线解锁的信标文件")
		identity := flags.String("identity", "", "托管方发布的 age 恢复私钥文件")
		saveBeacon := flags.String("save-beacon", "", "保存在线验证过的信标")
		if err := parseFlags(flags, args[1:], input, output); err != nil {
			return err
		}
		if *identity != "" && *beacon != "" {
			return errors.New("请选择信标文件或恢复私钥其中之一")
		}
		return op.restore(*input, *output, *beacon, *identity, *saveBeacon)

	case "keygen":
		flags := flag.NewFlagSet("keygen", flag.ContinueOnError)
		output := flags.String("output", "", "由托管方保管的私钥文件")
		if err := parseFlags(flags, args[1:], output); err != nil {
			return err
		}
		public, err := generateRecoveryIdentity(*output)
		if err != nil {
			return err
		}
		op.send("recipient", public, *output, "")
		return nil
	default:
		return fmt.Errorf("未知命令 %q", args[0])
	}
}

func parseFlags(flags *flag.FlagSet, args []string, required ...*string) error {
	flags.SetOutput(io.Discard)
	if err := flags.Parse(args); err != nil {
		return err
	}
	if flags.NArg() != 0 {
		return errors.New("命令包含多余参数")
	}
	for _, field := range required {
		if *field == "" {
			return errors.New("命令缺少必要参数")
		}
	}
	return nil
}

func readRecoveryIdentity(path string) (age.Identity, error) {
	file, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer file.Close()
	data, err := io.ReadAll(io.LimitReader(file, 4097))
	if err != nil {
		return nil, err
	}
	if len(data) > 4096 {
		return nil, errors.New("恢复私钥文件过大")
	}
	identities, err := age.ParseIdentities(strings.NewReader(string(data)))
	if err != nil {
		// Some parser errors contain input text. Never put private-key contents in output.
		return nil, errors.New("恢复私钥文件无效")
	}
	if len(identities) != 1 {
		return nil, errors.New("恢复私钥文件应只包含一把私钥")
	}
	return identities[0], nil
}

func generateRecoveryIdentity(path string) (string, error) {
	identity, err := age.GenerateX25519Identity()
	if err != nil {
		return "", err
	}
	file, err := createPrivateKeyFile(path)
	if err != nil {
		return "", err
	}
	_, writeErr := fmt.Fprintln(file, identity.String())
	if err := errors.Join(writeErr, file.Sync()); err != nil {
		return "", errors.Join(err, deleteOpened(file), file.Close())
	}
	if err := file.Close(); err != nil {
		return "", err
	}
	return identity.Recipient().String(), nil
}
