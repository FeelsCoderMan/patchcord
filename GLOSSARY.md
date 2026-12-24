# Patchcord

Two devices on the same router send files and share a screen directly with each other.

## Language

**Device**:
One running copy of Patchcord on a computer.
_Avoid_: Client, server, host, peer

**Requester**:
The device that asks for a connection, stream or file batch. It shows the code.
_Avoid_: Sender, initiator

**Responder**:
The device that receives a request. Its user types the code or rejects.
_Avoid_: Receiver, target

**Code**:
Six digits that approve exactly one request. It expires after a set time or number of wrong tries.
_Avoid_: PIN, password, token

**Connection**:
An approved, encrypted link between two devices. Streams and file batches need one.
_Avoid_: Session, pairing

**File batch**:
The list of files, with names and sizes, that one code approves. Changing the list needs a new code.
_Avoid_: Transfer, upload

**Stream**:
A live, view-only picture of one device's monitor on the other device.
_Avoid_: Cast, broadcast, call

**Viewer**:
The window that shows a stream. It shows nothing private, because it may itself be shared in a video call.
_Avoid_: Player
