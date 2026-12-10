#ifndef FAKE_STREAM_H
#define FAKE_STREAM_H

#include <cstddef>
#include <cstdint>

class Stream {
public:
    virtual ~Stream() = default;
    virtual int available() = 0;
    virtual int read() = 0;
    virtual int peek() = 0;
    virtual void flush() = 0;
    virtual size_t write(uint8_t value) = 0;
    virtual size_t write(const uint8_t* buffer, size_t size) {
        size_t bytesWritten = 0;
        while (bytesWritten < size) {
            const size_t byteWriteResult = write(buffer[bytesWritten]);
            if (byteWriteResult == 0) {
                break;
            }
            bytesWritten += byteWriteResult;
        }
        return bytesWritten;
    }
};

#endif // FAKE_STREAM_H