class MockPic32Mailbox:
    def __init__(self):
        self.commands = []

    def write(self, frame):
        if len(frame) < 4 or frame[0] != 0xEC:
            return False
        payload_length = frame[1]
        if payload_length == 0 or payload_length > 16 or len(frame) != payload_length + 3:
            return False
        checksum = 0
        for value in frame[:-1]:
            checksum ^= value
        if checksum != frame[-1]:
            return False
        self.commands.append(bytes(frame[2:-1]))
        return True
