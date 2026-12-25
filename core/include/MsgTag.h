#ifndef __MSGTAG_H__
#define __MSGTAG_H__

    // Message tags between a task master and its tracing tasks.
#define MESSAGE_ERROR       0x00

#define MESSAGE_SCENE       0x01    // master -> task: the scene
#define MESSAGE_TILE        0x02    // master -> task: a tile to trace
#define MESSAGE_PIXELS      0x03    // task -> master: a traced tile's pixels
#define MESSAGE_HELLO       0x04    // task -> master: first message on a connection
#define MESSAGE_REQUEST     0x05    // task -> master: ready for a tile
#define MESSAGE_STOP        0x06    // master -> task: stop
#define MESSAGE_HEARTBEAT   0x07    // both ways: still here, when the line is quiet
#define MESSAGE_DATA        0x08    // master -> task: a file the next scene names by its key
#define MESSAGE_FRAME       0x09    // master -> task: the scene steps to another frame
#define MESSAGE_GREETING    0x0A    // master -> serving engine: first message on a connection the master made
#define MESSAGE_REFUSED     0x0B    // serving engine -> master: not now (busy), or never (another version)
#define MESSAGE_CHALLENGE   0x0C    // serving engine -> master: prove you hold the farm's key
#define MESSAGE_ANSWER      0x0D    // master -> serving engine: the proof
#define MESSAGE_PROOF       0x0E    // serving engine -> master: the engine's own
#define MESSAGE_SHARE       0x0F    // task -> master: how many of the engine's tasks may trace, beside its other renders

#endif
