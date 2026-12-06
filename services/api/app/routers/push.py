"""Web Push subscriptions: the web app turns notifications on/off for this browser."""

from fastapi import APIRouter, Depends
from pydantic import BaseModel, Field

from ..auth import current_user
from ..config import settings
from ..db import execute, get_db
from ..errors import api_error
from ..notify import notify
from ..push import enabled

router = APIRouter(prefix="/push", tags=["push"])


class Keys(BaseModel):
    p256dh: str = Field(max_length=255)
    auth: str = Field(max_length=255)


class Subscription(BaseModel):
    endpoint: str = Field(max_length=700)
    keys: Keys


class Endpoint(BaseModel):
    endpoint: str = Field(max_length=700)


@router.get("/public-key")
def public_key():
    """The VAPID public key the browser subscribes with; null = push not set up on the server."""
    return {"public_key": settings.vapid_public_key or None}


@router.post("/subscribe", status_code=204)
def subscribe(sub: Subscription, user=Depends(current_user), conn=Depends(get_db)):
    # Same browser again (or another user signing in on it): keep one row, owned by this user
    execute(
        conn,
        """INSERT INTO push_subscriptions (user_id, endpoint, p256dh, auth)
           VALUES (:u, :e, :p, :a)
           ON DUPLICATE KEY UPDATE user_id = :u, p256dh = :p, auth = :a""",
        u=user["user_id"], e=sub.endpoint, p=sub.keys.p256dh, a=sub.keys.auth,
    )


@router.post("/unsubscribe", status_code=204)
def unsubscribe(body: Endpoint, user=Depends(current_user), conn=Depends(get_db)):
    execute(
        conn,
        "DELETE FROM push_subscriptions WHERE endpoint = :e AND user_id = :u",
        e=body.endpoint, u=user["user_id"],
    )


@router.post("/test")
def test(user=Depends(current_user), conn=Depends(get_db)):
    """Send a test notification to all of the user's devices."""
    if not enabled():
        raise api_error(503, "push_not_configured", "Notifications are not set up on the server")
    return {"delivered": notify(conn, user["user_id"], "test", "Notifications are on.")}
