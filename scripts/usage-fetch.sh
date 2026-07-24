#!/bin/bash
# Claude Code の使用量（5h / week / fable）を OAuth usage API から取る。
# トークンは実行時に ~/.claude/.credentials.json から読む。出力は使用率のみ。
set -euo pipefail

# macOS: Keychain / Linux: ~/.claude/.credentials.json
CRED_JSON=$(security find-generic-password -s "Claude Code-credentials" -w 2>/dev/null \
  || cat "$HOME/.claude/.credentials.json" 2>/dev/null || true)
TOKEN=$(echo "$CRED_JSON" | jq -r '.claudeAiOauth.accessToken // .access_token // empty' 2>/dev/null)
if [ -z "$TOKEN" ]; then
  echo "no-token" >&2
  exit 1
fi

RESP=$(curl -sf --max-time 20 "https://api.anthropic.com/api/oauth/usage" \
  -H "Authorization: Bearer $TOKEN" \
  -H "anthropic-beta: oauth-2025-04-20" \
  -H "Content-Type: application/json") || { echo "fetch-failed" >&2; exit 1; }

if [ "${1:-}" = "--limits" ]; then
  # limits 配列の種別と percent だけ表示（何の上限がどのキーで来てるか調べる用）
  echo "$RESP" | jq '[.limits[]? | {kind, group, percent, scope}]'
  exit 0
fi

if [ "${1:-}" = "--shape" ]; then
  # デバッグ: 構造だけ（値は utilization 系のみ）を表示。トークンや個人情報は出さない
  echo "$RESP" | jq 'def shape: if type=="object" then with_entries(.value |= shape)
    elif type=="array" then (if length>0 then [.[0]|shape] else [] end)
    else (if (type=="number") then . else type end) end; shape'
  exit 0
fi

echo "$RESP"
