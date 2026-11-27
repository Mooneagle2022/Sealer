package main

import (
	"context"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"strconv"
	"time"

	chain "github.com/drand/drand/v2/common"
	"github.com/drand/drand/v2/crypto"
	"github.com/drand/kyber"
)

const (
	quicknetHash = "52db9ba70e0cc0f6eaf7803dd07447a1f5477735fd3f661792ba94600c84e971"
	quicknetKey  = "83cf0f2896adee7eb8b5f01fcad3912212c437e0073e911fb90022d3e760183c8c4b450b6a0a6c3ac6a5776a2d1064510d1fec758c921cc22b0e17e63aaf4bcb5ed66304de9cf809bd274ca73bab4af5a6e9c76a4bc09e76eae8991ef5ece45a"
	genesis      = int64(1692803367)
	period       = int64(3)
	maxBeacon    = 4096
	maxRound     = uint64((253402300799-genesis)/period + 1)
)

var relayURLs = []string{"https://api.drand.sh", "https://drand.cloudflare.com", "https://api2.drand.sh", "https://api3.drand.sh"}

type beaconDocument struct {
	Chain     string `json:"chain"`
	Round     uint64 `json:"round"`
	Signature string `json:"signature"`
}

type beaconFetchError struct {
	round uint64
	cause error
}

func (e *beaconFetchError) Error() string {
	return fmt.Sprintf("未获得第 %d 轮信标（计划时间 %s）。可能尚未发布，或当前无法连接信标入口: %v",
		e.round, roundTime(e.round).Format(time.RFC3339), e.cause)
}

func (e *beaconFetchError) Unwrap() error { return e.cause }

type quicknet struct {
	scheme   *crypto.Scheme
	key      kyber.Point
	client   *http.Client
	imported *beaconDocument
	used     *beaconDocument
	fetchErr error
}

func newQuicknet(importPath string) (*quicknet, error) {
	scheme, err := crypto.GetSchemeByID(crypto.SigsOnG1ID)
	if err != nil {
		return nil, err
	}
	encoded, err := hex.DecodeString(quicknetKey)
	if err != nil {
		return nil, err
	}
	key := scheme.KeyGroup.Point()
	if err := key.UnmarshalBinary(encoded); err != nil {
		return nil, err
	}
	n := &quicknet{scheme: scheme, key: key, client: &http.Client{
		Timeout:       6 * time.Second,
		CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
	}}
	if importPath == "" {
		return n, nil
	}
	f, err := os.Open(importPath)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	var b beaconDocument
	if err := readBeacon(f, &b); err != nil {
		return nil, fmt.Errorf("读取信标文件: %w", err)
	}
	if b.Chain != quicknetHash {
		return nil, errors.New("信标文件的网络标识与 Quicknet 不符")
	}
	if _, err := n.verify(b, b.Round); err != nil {
		return nil, err
	}
	n.imported = &b
	return n, nil
}

func readBeacon(r io.Reader, b *beaconDocument) error {
	data, err := io.ReadAll(io.LimitReader(r, maxBeacon+1))
	if err != nil {
		return err
	}
	if len(data) > maxBeacon {
		return errors.New("信标文件过大")
	}
	return json.Unmarshal(data, b)
}

func (n *quicknet) Scheme() crypto.Scheme  { return *n.scheme }
func (n *quicknet) PublicKey() kyber.Point { return n.key }
func (n *quicknet) ChainHash() string      { return quicknetHash }
func (n *quicknet) SwitchChainHash(string) error {
	return errors.New("仅支持固定的 Quicknet 公钥")
}

func (n *quicknet) Current(at time.Time) uint64 {
	if at.Unix() < genesis {
		return 0
	}
	return uint64((at.Unix()-genesis)/period) + 1
}

func roundTime(round uint64) time.Time {
	return time.Unix(genesis+(int64(round)-1)*period, 0).UTC()
}

func roundAtOrAfter(at time.Time) (uint64, error) {
	seconds := at.Unix() - genesis
	if seconds < 0 || at.Year() > 9999 {
		return 0, errors.New("解锁时间超出支持范围")
	}
	round := uint64(seconds/period) + 1
	if roundTime(round).Before(at) {
		round++
	}
	if round > maxRound {
		return 0, errors.New("解锁时间超出支持范围")
	}
	return round, nil
}

func (n *quicknet) verify(b beaconDocument, expected uint64) ([]byte, error) {
	if b.Chain != quicknetHash || b.Round == 0 || b.Round > maxRound || (expected != 0 && b.Round != expected) {
		return nil, errors.New("信标的网络或轮次与加密包不符")
	}
	signature, err := hex.DecodeString(b.Signature)
	if err != nil {
		return nil, fmt.Errorf("无效的信标签名: %w", err)
	}
	if err := n.scheme.VerifyBeacon(&chain.Beacon{Round: b.Round, Signature: signature}, n.key.Clone()); err != nil {
		return nil, fmt.Errorf("Quicknet 信标签名验证失败: %w", err)
	}
	return signature, nil
}

func (n *quicknet) fetch(endpoint string, expected uint64) (beaconDocument, []byte, error) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	type result struct {
		beacon    beaconDocument
		signature []byte
		err       error
	}
	results := make(chan result, len(relayURLs))
	for _, relay := range relayURLs {
		go func() {
			b, err := n.request(ctx, relay+"/"+quicknetHash+"/public/"+endpoint, expected == 0)
			var signature []byte
			if err == nil {
				signature, err = n.verify(b, expected)
			}
			if err == nil && expected == 0 {
				offset := time.Since(roundTime(b.Round))
				if offset > time.Minute || offset < -time.Minute {
					err = errors.New("本机时间与 Quicknet 信标相差超过一分钟")
				}
			}
			results <- result{b, signature, err}
		}()
	}
	var firstErr error
	for range relayURLs {
		out := <-results
		if out.err == nil {
			return out.beacon, out.signature, nil
		}
		if firstErr == nil {
			firstErr = out.err
		}
	}
	return beaconDocument{}, nil, firstErr
}

func (n *quicknet) request(ctx context.Context, url string, latest bool) (beaconDocument, error) {
	var b beaconDocument
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, url, nil)
	if err != nil {
		return b, err
	}
	req.Header.Set("Accept", "application/json")
	if latest {
		req.Header.Set("Cache-Control", "no-cache")
	}
	reply, err := n.client.Do(req)
	if err != nil {
		return b, err
	}
	defer reply.Body.Close()
	if reply.StatusCode != http.StatusOK {
		return b, fmt.Errorf("信标入口返回 HTTP %d", reply.StatusCode)
	}
	if err := readBeacon(reply.Body, &b); err != nil {
		return b, err
	}
	b.Chain = quicknetHash
	return b, nil
}

func (n *quicknet) checkFuture(round uint64) error {
	latest, _, err := n.fetch("latest", 0)
	if err != nil {
		return fmt.Errorf("无法验证 Quicknet 当前轮次: %w", err)
	}
	now := time.Now()
	if round <= latest.Round || !roundTime(round).After(now) {
		return errors.New("解锁时间已到，请选择未来时间")
	}
	return nil
}

func (n *quicknet) Signature(round uint64) ([]byte, error) {
	if round == 0 || round > maxRound {
		n.fetchErr = errors.New("加密包中的信标轮次超出支持范围")
		return nil, n.fetchErr
	}
	if n.imported != nil {
		signature, err := n.verify(*n.imported, round)
		n.fetchErr = err
		return signature, err
	}
	endpoint := strconv.FormatUint(round, 10)
	b, signature, err := n.fetch(endpoint, round)
	if err != nil && !time.Now().Before(roundTime(round)) {
		time.Sleep(2 * time.Second)
		b, signature, err = n.fetch(endpoint, round)
	}
	if err != nil {
		n.fetchErr = &beaconFetchError{round: round, cause: err}
		return nil, n.fetchErr
	}
	n.used = &b
	return signature, nil
}
