from uuid import uuid4

from . import push
from .db import execute

TITLE = "CarbonCrops"


def notify(conn, user_id, notif_type, message, url="/"):
    """Record a notification and send it to the user's devices as Web Push.

    Returns how many devices it reached (0 = the user hasn't turned notifications on,
    or VAPID keys aren't set; the row is then marked 'failed').
    """
    notification_id = str(uuid4())
    execute(
        conn,
        """INSERT INTO notifications (notification_id, user_id, channel, notif_type, message, status)
           VALUES (:id, :uid, 'push', :type, :msg, 'pending')""",
        id=notification_id,
        uid=user_id,
        type=notif_type,
        msg=message,
    )
    delivered = push.send_to_user(
        conn, user_id, {"title": TITLE, "body": message, "url": url, "tag": notif_type}
    )
    execute(
        conn,
        """UPDATE notifications
           SET status = :status, sent_at = IF(:status = 'sent', NOW(), NULL), error_message = :err
           WHERE notification_id = :id""",
        id=notification_id,
        status="sent" if delivered else "failed",
        err=None if delivered else "no device with notifications on",
    )
    return delivered
