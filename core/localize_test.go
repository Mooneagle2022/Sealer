package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"testing"
)

func TestEventLanguage(t *testing.T) {
	for _, language := range []string{"zh_CN", "en"} {
		t.Run(language, func(t *testing.T) {
			t.Setenv("SEALER_LANGUAGE", language)
			var output bytes.Buffer
			op := operation{encoder: json.NewEncoder(&output)}
			const path = `D:\恢复成功\原件.sealer`
			op.send("restored", "恢复成功", path, "")
			var got event
			if err := json.Unmarshal(output.Bytes(), &got); err != nil {
				t.Fatal(err)
			}
			want := "恢复成功"
			if language == "en" {
				want = "Restore succeeded"
			}
			if got.Message != want || got.Path != path || got.Type != "restored" {
				t.Fatalf("unexpected localized event: %+v", got)
			}
		})
	}
}

func TestBeaconFailureEvent(t *testing.T) {
	t.Setenv("SEALER_LANGUAGE", "en")
	var output bytes.Buffer
	op := operation{encoder: json.NewEncoder(&output)}
	op.reportError(&beaconFetchError{round: 34474612, cause: errors.New("信标入口返回 HTTP 404")})
	var got event
	if err := json.Unmarshal(output.Bytes(), &got); err != nil {
		t.Fatal(err)
	}
	if got.Type != "error" || got.Unlock != "2026-12-02T16:00:00Z" ||
		got.BeaconFailure == nil || got.BeaconFailure.Round != 34474612 ||
		got.BeaconFailure.Reason != "Beacon endpoint returned HTTP 404" ||
		got.Message != "Could not obtain beacon round 34474612 (scheduled time 2026-12-02T16:00:00Z). It may not have been published, or the beacon endpoint is unreachable: Beacon endpoint returned HTTP 404" {
		t.Fatalf("unexpected beacon error event: %s", output.String())
	}
}
