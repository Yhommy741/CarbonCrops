"""Web Push: notifications to the CarbonCrops web app (PWA) on the user's phone or PC.

The browser subscribes (apps/web/src/push.js -> POST /api/push/subscribe) and the
service worker (apps/web/public/sw.js) shows what arrives, even with the app closed.
Sending needs a VAPID key pair in VAPID_PUBLIC_KEY / VAPID_PRIVATE_KEY; make one with

    python -m app.push generate-keys
"""

import base64
import json
import logging
import sys

from pywebpush import WebPushException, webpush

from .config import settings
from .db import execute, fetch_all

log = logging.getLogger("push")

TTL_S = 24 * 3600  # the push service keeps an undelivered message this long (phone offline)


def enabled():
    return bool(settings.vapid_public_key and settings.vapid_private_key)


def send_to_user(conn, user_id, payload):
    """Send payload (title, body, url, tag) to every device of the user. Returns how many got it.

    A subscription the push service says is gone (404/410: app uninstalled,
    permission revoked) is deleted.
    """
    if not enabled():
        log.warning("VAPID keys not set, push to %s skipped", user_id)
        return 0
    subscriptions = fetch_all(
        conn, "SELECT endpoint, p256dh, auth FROM push_subscriptions WHERE user_id = :u", u=user_id
    )
    delivered = 0
    for s in subscriptions:
        try:
            webpush(
                subscription_info={"endpoint": s["endpoint"], "keys": {"p256dh": s["p256dh"], "auth": s["auth"]}},
                data=json.dumps(payload),
                vapid_private_key=settings.vapid_private_key,
                vapid_claims={"sub": settings.vapid_subject},  # new dict: webpush adds aud/exp to it
                ttl=TTL_S,
            )
            delivered += 1
        except WebPushException as err:
            status = err.response.status_code if err.response is not None else None
            if status in (404, 410):
                execute(conn, "DELETE FROM push_subscriptions WHERE endpoint = :e", e=s["endpoint"])
                log.info("push subscription expired, removed")
            else:
                log.warning("push failed (%s): %s", status, err)
    return delivered


def generate_keys():
    """A new VAPID key pair (P-256) as base64url strings, the format .env expects."""
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec

    def b64(raw):
        return base64.urlsafe_b64encode(raw).rstrip(b"=").decode()

    key = ec.generate_private_key(ec.SECP256R1())
    private = b64(key.private_numbers().private_value.to_bytes(32, "big"))
    public = b64(key.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint))
    return public, private


if __name__ == "__main__":
    if sys.argv[1:] == ["generate-keys"]:
        public, private = generate_keys()
        print(f"VAPID_PUBLIC_KEY={public}\nVAPID_PRIVATE_KEY={private}")
    else:
        print("usage: python -m app.push generate-keys")
