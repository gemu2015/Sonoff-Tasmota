# eBUS arbitration host test

Runs the real `ebus_crc8`, `ebus_CalculateCRC(Wire)`, `Ebm_QueueTelegram`, `Eba_WriteAddr`, `Eba_StreamTelegram`,
`Eba_Close`, `Eba_TrackOwn` and `Eba_OnSymbol` from `xsns_53_sml.ino` on the host. Only the serial port, the clock
and the passive decoder are faked. `./run.sh` tests the working tree, `./run.sh <rev>` an older revision (CRC only).

Covers: the CRC of a request with 0xaa/0xa9 in it (over the wire bytes), a captured master-slave telegram
(`7f 08 b5 09 05 54 02 00 47 0a 94 00 08 02 01 47 0a 28 d0 dd 43 10 00 aa`) closed with ACK + SYN, a wrong slave CRC
(NAK), broadcast, master-master, NAK from the receiver, escape bytes in the slave reply, a request re-staged while our
own telegram is on the bus, the lock SYNs before the next bid, and an auto-SYN cutting the telegram.
