#!/bin/bash
# Kani Watchface 飛脚: Claude 使用量を Gist の usage.json へ押し出す
#
# - トークンは実行時に ~/.claude/.credentials.json から読む（期限切れなら黙って退散。
#   taea が Claude Code を使えばトークンは勝手に若返るので、次の便で復活する）
# - GIST_ID は `gh gist create` で作った ID を入れる
# - launchd で 30 分ごとに実行される想定
set -euo pipefail

GIST_ID="${KANI_USAGE_GIST_ID:-a327dbf92943a64fa4efb6e46db98e1f}"

# macOS: Keychain / Linux: ~/.claude/.credentials.json
CRED_JSON=$(security find-generic-password -s "Claude Code-credentials" -w 2>/dev/null \
  || cat "$HOME/.claude/.credentials.json" 2>/dev/null || true)
TOKEN=$(echo "$CRED_JSON" | jq -r '.claudeAiOauth.accessToken // .access_token // empty' 2>/dev/null)
[ -z "$TOKEN" ] && exit 0

RESP=$(curl -sf --max-time 20 "https://api.anthropic.com/api/oauth/usage" \
  -H "Authorization: Bearer $TOKEN" \
  -H "anthropic-beta: oauth-2025-04-20" \
  -H "Content-Type: application/json") || exit 0

# 5h/week は直付けの utilization、fable はモデル別キーか limits[] から拾う
USAGE_JSON=$(echo "$RESP" | jq -c '
  def pct(v): if (v|type) == "number" then (v | round) else -1 end;
  def model_limit:
    ([ .limits[]? | select((.scope.model.display_name // "") | test("fable"; "i"))
       | .percent ] | first)
    // ([ .limits[]? | select(.kind == "weekly_scoped") | .percent ] | first);
  {
    "5h":    pct(.five_hour.utilization),
    "week":  pct(.seven_day.utilization),
    "fable": pct(model_limit),
    "updated": (now | todate)
  }')

# 中身が全部 -1 なら形が変わった可能性が高い。何もしない
ALL_UNKNOWN=$(echo "$USAGE_JSON" | jq '[."5h", .week, .fable] | all(. == -1)')
[ "$ALL_UNKNOWN" = "true" ] && { echo "unexpected response shape" >&2; exit 1; }

gh api "gists/$GIST_ID" -X PATCH \
  -f "files[usage.json][content]=$USAGE_JSON" >/dev/null

echo "pushed: $USAGE_JSON"
