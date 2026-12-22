#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
: "${EINK_SITE:?Set EINK_SITE to the public DNS hostname before installing}"
case "$EINK_SITE" in
    ''|.*|*.|*[!a-zA-Z0-9.-]*) echo "Invalid EINK_SITE hostname" >&2; exit 2 ;;
esac
staged_caddy=$(mktemp)
trap 'rm -f "$staged_caddy"' EXIT
sed "s/{\$EINK_SITE:eink.example.com}/$EINK_SITE/" deploy/Caddyfile > "$staged_caddy"
caddy validate --config "$staged_caddy" --adapter caddyfile
getent passwd eink-gateway >/dev/null || useradd --system --no-create-home --shell /usr/sbin/nologin eink-gateway
install -d -m 0755 /opt/eink-gateway/vps /opt/eink-gateway/codex-spec/schemas /opt/eink-gateway/deploy
install -d -m 0750 -o root -g eink-gateway /etc/eink-gateway
install -m 0644 vps/*.py /opt/eink-gateway/vps/
install -m 0644 vps/templates_admin.html vps/field_widths.bin vps/tag_glyphs.json /opt/eink-gateway/vps/
install -m 0644 codex-spec/schemas/*.json /opt/eink-gateway/codex-spec/schemas/
install -m 0644 codex-spec/contract_tests.py /opt/eink-gateway/codex-spec/
install -m 0644 deploy/token_admin.py /opt/eink-gateway/deploy/
if [ ! -e /etc/eink-gateway/config.json ]; then
    install -m 0640 -o root -g eink-gateway deploy/config.json /etc/eink-gateway/config.json
fi
if [ ! -e /etc/eink-gateway/tokens.json ]; then
    printf '%s\n' '{"muse":[],"gateways":{}}' > /etc/eink-gateway/tokens.json
    chown root:eink-gateway /etc/eink-gateway/tokens.json
    chmod 0640 /etc/eink-gateway/tokens.json
fi
install -m 0644 deploy/eink-gateway.service deploy/eink-rules.service /etc/systemd/system/
systemctl daemon-reload
systemctl enable eink-gateway.service eink-rules.service
systemctl restart eink-gateway.service eink-rules.service
install -m 0644 "$staged_caddy" /etc/caddy/Caddyfile
systemctl enable caddy
systemctl restart caddy
