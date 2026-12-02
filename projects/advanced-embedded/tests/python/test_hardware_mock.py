from mock_hardware import MockPic32Mailbox

def test_accepts_valid_frame_and_records_payload():
    mailbox = MockPic32Mailbox()
    assert mailbox.write(bytes([0xEC, 2, 0x10, 0x20, 0xDE]))
    assert mailbox.commands == [bytes([0x10, 0x20])]

def test_rejects_bad_checksum_and_does_not_commit_command():
    mailbox = MockPic32Mailbox()
    assert not mailbox.write(bytes([0xEC, 2, 0x10, 0x20, 0x00]))
    assert mailbox.commands == []
