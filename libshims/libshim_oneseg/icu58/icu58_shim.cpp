/*
 * Minimal icu_58 compatibility shim for the stock libskia_LRX21V.so
 * (SC-01F oneseg data broadcast).
 *
 * The stock Skia imports exactly nine icu_58 symbols (StringPiece and
 * UnicodeString basics). Android 11 ships ICU 66 in the ART APEX, so
 * those symbols do not exist anywhere. This shim implements just
 * that surface with the ICU 58 UnicodeString object layout, because
 * libskia has inline accessors (length(), getBuffer(), isBogus())
 * compiled in that read the object directly:
 *
 *   32-bit object, 32 bytes: vptr + 28-byte union.
 *   fStackFields { int16_t fLengthAndFlags; uint16_t fBuffer[13]; }
 *   (UChar is uint16_t, not char16_t: the stock libskia imports
 *   PKt-mangled signatures, so this file uses uint16_t throughout.)
 *   fFields      { int16_t fLengthAndFlags; int16_t pad;
 *                  int32_t fLength; int32_t fCapacity;
 *                  uint16_t *fArray; }
 *   flags: kIsBogus=1, kUsingStackBuffer=2, kRefCounted=4,
 *          kBufferIsReadonly=8, kOpenGetBuffer=16,
 *          kAllStorageFlags=0x1f, kLengthShift=5,
 *          kMaxShortLength=0x3ff, kLengthIsLarge=0xffe0.
 *
 * Heap strings here are plain malloc buffers without the ICU
 * refcount word; kRefCounted is never set, so no other code will
 * look for a refcount before fArray. Copies are deep.
 *
 * doCaseCompare folds ASCII and Latin-1 letters only. Skia uses it
 * for font family name matching, where names are ASCII in practice;
 * full Unicode case folding would need the ICU data tables this
 * shim deliberately does not carry.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace icu_58 {

typedef int8_t UBool;
typedef int32_t UChar32;
typedef void *UClassID;

class UnicodeString;

class StringPiece {
public:
    StringPiece(const char *str);
    const char *data() const { return fPtr; }
    int32_t length() const { return fLength; }

private:
    const char *fPtr;
    int32_t fLength;
};

StringPiece::StringPiece(const char *str)
        : fPtr(str), fLength(str ? (int32_t)strlen(str) : 0) {}

class UObject {
public:
    virtual ~UObject();
    virtual UClassID getDynamicClassID() const;
    virtual UBool operator==(const UObject &other) const {
        return this == &other;
    }
};

UObject::~UObject() {}
UClassID UObject::getDynamicClassID() const {
    static int id;
    return &id;
}

class Replaceable : public UObject {
public:
    virtual ~Replaceable();
    virtual void extractBetween(int32_t start, int32_t limit,
                                UnicodeString &dst) const;
    virtual void handleReplaceBetween(int32_t start, int32_t limit,
                                      const UnicodeString &text);
    virtual void copy(int32_t start, int32_t limit, int32_t dest) = 0;
    virtual UBool hasMetaData() const;
    virtual Replaceable *clone() const;
    virtual int32_t getLength() const = 0;
    virtual uint16_t getCharAt(int32_t offset) const = 0;
    virtual UChar32 getChar32At(int32_t offset) const = 0;
};

Replaceable::~Replaceable() {}
void Replaceable::extractBetween(int32_t, int32_t, UnicodeString &) const {}
void Replaceable::handleReplaceBetween(int32_t, int32_t,
                                       const UnicodeString &) {}
UBool Replaceable::hasMetaData() const { return 0; }
Replaceable *Replaceable::clone() const { return nullptr; }

class UnicodeString : public Replaceable {
public:
    UnicodeString();
    UnicodeString(const uint16_t *text);
    UnicodeString(const UnicodeString &that);
    virtual ~UnicodeString();
    UnicodeString &operator=(const UnicodeString &that);

    static UnicodeString fromUTF8(StringPiece utf8);

    UnicodeString &doReplace(int32_t start, int32_t length,
                             const UnicodeString &src,
                             int32_t srcStart, int32_t srcLength);
    int8_t doCaseCompare(int32_t start, int32_t length,
                         const uint16_t *srcChars,
                         int32_t srcStart, int32_t srcLength,
                         uint32_t options) const;

    // Replaceable overrides (vtable order must match ICU 58).
    virtual UClassID getDynamicClassID() const;
    virtual UBool operator==(const UObject &other) const;
    virtual void extractBetween(int32_t start, int32_t limit,
                                UnicodeString &dst) const;
    virtual void handleReplaceBetween(int32_t start, int32_t limit,
                                      const UnicodeString &text);
    virtual void copy(int32_t start, int32_t limit, int32_t dest);
    virtual UBool hasMetaData() const;
    virtual Replaceable *clone() const;
    virtual int32_t getLength() const;
    virtual uint16_t getCharAt(int32_t offset) const;
    virtual UChar32 getChar32At(int32_t offset) const;

private:
    enum {
        kIsBogus = 1,
        kUsingStackBuffer = 2,
        kRefCounted = 4,
        kBufferIsReadonly = 8,
        kOpenGetBuffer = 16,
        kAllStorageFlags = 0x1f,
        kLengthShift = 5,
        kMaxShortLength = 0x3ff,
        kLengthIsLarge = 0xffe0,
        kShortString = kUsingStackBuffer,
        US_STACKBUF_SIZE = 13,
    };

    union StackBufferOrFields {
        struct {
            int16_t fLengthAndFlags;
            uint16_t fBuffer[US_STACKBUF_SIZE];
        } fStackFields;
        struct {
            int16_t fLengthAndFlags;
            int16_t fPad;
            int32_t fLength;
            int32_t fCapacity;
            uint16_t *fArray;
        } fFields;
    } fUnion;

    int16_t flags() const { return fUnion.fFields.fLengthAndFlags; }
    bool isBogus() const { return (flags() & kIsBogus) != 0; }
    bool usingStack() const { return (flags() & kUsingStackBuffer) != 0; }
    int32_t length() const {
        if (isBogus()) return 0;
        int16_t lf = flags();
        if ((lf & kLengthIsLarge) == kLengthIsLarge && !usingStack()) {
            return fUnion.fFields.fLength;
        }
        return (int16_t)(lf >> kLengthShift) & kMaxShortLength;
    }
    const uint16_t *buffer() const {
        return usingStack() ? fUnion.fStackFields.fBuffer
                            : fUnion.fFields.fArray;
    }
    uint16_t *mutableBuffer() {
        return usingStack() ? fUnion.fStackFields.fBuffer
                            : fUnion.fFields.fArray;
    }
    void setBogus() {
        fUnion.fFields.fLengthAndFlags = kIsBogus;
        fUnion.fFields.fArray = nullptr;
        fUnion.fFields.fCapacity = 0;
        fUnion.fFields.fLength = 0;
    }
    void setLengthAndFlags(int32_t len, int16_t storageFlags) {
        if (len <= kMaxShortLength && (storageFlags & kUsingStackBuffer)) {
            fUnion.fFields.fLengthAndFlags =
                    (int16_t)((len << kLengthShift) | storageFlags);
        } else {
            fUnion.fFields.fLength = len;
            fUnion.fFields.fLengthAndFlags =
                    (int16_t)(kLengthIsLarge | storageFlags);
        }
    }
    void releaseArray() {
        if (!usingStack() && !(flags() & kBufferIsReadonly)) {
            free(fUnion.fFields.fArray);
        }
    }
    // Ensure writable storage for at least capacity code units,
    // preserving current contents up to keepLength.
    bool ensureCapacity(int32_t capacity, int32_t keepLength);
    void assignFrom(const uint16_t *src, int32_t srcLength);
};

static_assert(sizeof(void *) != 4 || sizeof(UnicodeString) == 32,
              "ICU58 UnicodeString must be 32 bytes on 32-bit");

UnicodeString::UnicodeString() {
    fUnion.fStackFields.fLengthAndFlags = kShortString;
    fUnion.fStackFields.fBuffer[0] = 0;
}

UnicodeString::UnicodeString(const uint16_t *text) {
    fUnion.fStackFields.fLengthAndFlags = kShortString;
    fUnion.fStackFields.fBuffer[0] = 0;
    if (text == nullptr) {
        setBogus();
        return;
    }
    int32_t len = 0;
    while (text[len] != 0) ++len;
    assignFrom(text, len);
}

UnicodeString::UnicodeString(const UnicodeString &that) {
    fUnion.fStackFields.fLengthAndFlags = kShortString;
    fUnion.fStackFields.fBuffer[0] = 0;
    if (that.isBogus()) {
        setBogus();
        return;
    }
    assignFrom(that.buffer(), that.length());
}

UnicodeString::~UnicodeString() { releaseArray(); }

UnicodeString &UnicodeString::operator=(const UnicodeString &that) {
    if (this == &that) return *this;
    if (that.isBogus()) {
        releaseArray();
        setBogus();
        return *this;
    }
    // Copy first in case that aliases our buffer.
    int32_t len = that.length();
    uint16_t *tmp = nullptr;
    const uint16_t *src = that.buffer();
    if (len > 0) {
        tmp = (uint16_t *)malloc((size_t)len * sizeof(uint16_t));
        if (tmp == nullptr) {
            releaseArray();
            setBogus();
            return *this;
        }
        memcpy(tmp, src, (size_t)len * sizeof(uint16_t));
    }
    releaseArray();
    fUnion.fStackFields.fLengthAndFlags = kShortString;
    fUnion.fStackFields.fBuffer[0] = 0;
    assignFrom(tmp, len);
    free(tmp);
    return *this;
}

bool UnicodeString::ensureCapacity(int32_t capacity, int32_t keepLength) {
    if (capacity <= US_STACKBUF_SIZE && usingStack()) return true;
    if (!usingStack() && fUnion.fFields.fCapacity >= capacity &&
        !(flags() & kBufferIsReadonly)) {
        return true;
    }
    int32_t newCap = capacity < 32 ? 32 : capacity;
    uint16_t *newArray =
            (uint16_t *)malloc((size_t)newCap * sizeof(uint16_t));
    if (newArray == nullptr) return false;
    if (keepLength > 0 && buffer() != nullptr) {
        memcpy(newArray, buffer(), (size_t)keepLength * sizeof(uint16_t));
    }
    releaseArray();
    fUnion.fFields.fArray = newArray;
    fUnion.fFields.fCapacity = newCap;
    fUnion.fFields.fLength = keepLength;
    fUnion.fFields.fLengthAndFlags = (int16_t)kLengthIsLarge;
    return true;
}

void UnicodeString::assignFrom(const uint16_t *src, int32_t srcLength) {
    if (srcLength <= 0) {
        setLengthAndFlags(0, kShortString);
        fUnion.fStackFields.fBuffer[0] = 0;
        return;
    }
    if (srcLength <= US_STACKBUF_SIZE) {
        memcpy(fUnion.fStackFields.fBuffer, src,
               (size_t)srcLength * sizeof(uint16_t));
        if (srcLength < US_STACKBUF_SIZE) {
            fUnion.fStackFields.fBuffer[srcLength] = 0;
        }
        setLengthAndFlags(srcLength, kShortString);
        return;
    }
    if (!ensureCapacity(srcLength, 0)) {
        setBogus();
        return;
    }
    memcpy(fUnion.fFields.fArray, src,
           (size_t)srcLength * sizeof(uint16_t));
    setLengthAndFlags(srcLength, 0);
}

UnicodeString UnicodeString::fromUTF8(StringPiece utf8) {
    UnicodeString result;
    const unsigned char *p = (const unsigned char *)utf8.data();
    int32_t n = utf8.length();
    if (p == nullptr || n <= 0) return result;
    // Worst case: one UTF-16 unit per UTF-8 byte.
    uint16_t *tmp = (uint16_t *)malloc((size_t)n * sizeof(uint16_t));
    if (tmp == nullptr) {
        result.setBogus();
        return result;
    }
    int32_t out = 0;
    int32_t i = 0;
    while (i < n) {
        unsigned char c = p[i];
        uint32_t cp;
        int32_t cont;
        if (c < 0x80) {
            cp = c;
            cont = 0;
        } else if ((c & 0xe0) == 0xc0) {
            cp = c & 0x1f;
            cont = 1;
        } else if ((c & 0xf0) == 0xe0) {
            cp = c & 0x0f;
            cont = 2;
        } else if ((c & 0xf8) == 0xf0) {
            cp = c & 0x07;
            cont = 3;
        } else {
            cp = 0xfffd;
            cont = 0;
        }
        bool ok = true;
        for (int32_t k = 1; k <= cont; ++k) {
            if (i + k >= n || (p[i + k] & 0xc0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (p[i + k] & 0x3f);
        }
        if (!ok || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
            tmp[out++] = 0xfffd;
            i += 1;
            continue;
        }
        i += cont + 1;
        if (cp < 0x10000) {
            tmp[out++] = (uint16_t)cp;
        } else {
            cp -= 0x10000;
            tmp[out++] = (uint16_t)(0xd800 + (cp >> 10));
            tmp[out++] = (uint16_t)(0xdc00 + (cp & 0x3ff));
        }
    }
    result.assignFrom(tmp, out);
    free(tmp);
    return result;
}

UnicodeString &UnicodeString::doReplace(int32_t start, int32_t length,
                                        const UnicodeString &src,
                                        int32_t srcStart,
                                        int32_t srcLength) {
    if (isBogus()) return *this;
    int32_t oldLength = this->length();
    if (start < 0) start = 0;
    if (start > oldLength) start = oldLength;
    if (length < 0) length = 0;
    if (start + length > oldLength) length = oldLength - start;
    int32_t srcTotal = src.isBogus() ? 0 : src.length();
    if (srcStart < 0) srcStart = 0;
    if (srcStart > srcTotal) srcStart = srcTotal;
    if (srcLength < 0 || srcStart + srcLength > srcTotal) {
        srcLength = srcTotal - srcStart;
    }
    int32_t newLength = oldLength - length + srcLength;
    // Snapshot source (may alias this).
    uint16_t *srcCopy = nullptr;
    if (srcLength > 0) {
        srcCopy = (uint16_t *)malloc((size_t)srcLength * sizeof(uint16_t));
        if (srcCopy == nullptr) {
            setBogus();
            return *this;
        }
        memcpy(srcCopy, src.buffer() + srcStart,
               (size_t)srcLength * sizeof(uint16_t));
    }
    if (!ensureCapacity(newLength, oldLength)) {
        free(srcCopy);
        setBogus();
        return *this;
    }
    uint16_t *buf = mutableBuffer();
    int32_t tailStart = start + length;
    int32_t tailLength = oldLength - tailStart;
    if (tailLength > 0 && srcLength != length) {
        memmove(buf + start + srcLength, buf + tailStart,
                (size_t)tailLength * sizeof(uint16_t));
    }
    if (srcLength > 0) {
        memcpy(buf + start, srcCopy, (size_t)srcLength * sizeof(uint16_t));
    }
    free(srcCopy);
    if (usingStack()) {
        setLengthAndFlags(newLength, kShortString);
        if (newLength < US_STACKBUF_SIZE) buf[newLength] = 0;
    } else {
        setLengthAndFlags(newLength, 0);
    }
    return *this;
}

static uint16_t foldCase(uint16_t c) {
    if (c >= 'A' && c <= 'Z') return (uint16_t)(c + ('a' - 'A'));
    // Latin-1 supplement capitals, excluding multiplication sign.
    if (c >= 0x00c0 && c <= 0x00de && c != 0x00d7) {
        return (uint16_t)(c + 0x20);
    }
    return c;
}

int8_t UnicodeString::doCaseCompare(int32_t start, int32_t length,
                                    const uint16_t *srcChars,
                                    int32_t srcStart, int32_t srcLength,
                                    uint32_t /*options*/) const {
    if (isBogus()) return -1;
    int32_t thisLength = this->length();
    if (start < 0) start = 0;
    if (start > thisLength) start = thisLength;
    if (length < 0 || start + length > thisLength) {
        length = thisLength - start;
    }
    if (srcChars == nullptr) {
        srcLength = 0;
    } else {
        if (srcStart < 0) srcStart = 0;
        if (srcLength < 0) {
            srcLength = 0;
            while (srcChars[srcStart + srcLength] != 0) ++srcLength;
        }
    }
    const uint16_t *buf = buffer();
    int32_t common = length < srcLength ? length : srcLength;
    for (int32_t i = 0; i < common; ++i) {
        uint16_t a = foldCase(buf[start + i]);
        uint16_t b = foldCase(srcChars[srcStart + i]);
        if (a != b) return a < b ? -1 : 1;
    }
    if (length == srcLength) return 0;
    return length < srcLength ? -1 : 1;
}

UClassID UnicodeString::getDynamicClassID() const {
    static int id;
    return &id;
}

UBool UnicodeString::operator==(const UObject &other) const {
    if (other.getDynamicClassID() != getDynamicClassID()) return 0;
    const UnicodeString *o = static_cast<const UnicodeString *>(&other);
    if (isBogus() || o->isBogus()) return isBogus() && o->isBogus();
    int32_t len = length();
    if (len != o->length()) return 0;
    return memcmp(buffer(), o->buffer(),
                  (size_t)len * sizeof(uint16_t)) == 0;
}

void UnicodeString::extractBetween(int32_t start, int32_t limit,
                                   UnicodeString &dst) const {
    int32_t len = length();
    if (start < 0) start = 0;
    if (limit > len) limit = len;
    if (limit < start) limit = start;
    dst.releaseArray();
    dst.fUnion.fStackFields.fLengthAndFlags = kShortString;
    dst.assignFrom(buffer() + start, limit - start);
}

void UnicodeString::handleReplaceBetween(int32_t start, int32_t limit,
                                         const UnicodeString &text) {
    doReplace(start, limit - start, text, 0, text.length());
}

void UnicodeString::copy(int32_t start, int32_t limit, int32_t dest) {
    int32_t len = length();
    if (start < 0) start = 0;
    if (limit > len) limit = len;
    if (limit <= start || dest < 0 || dest >= len) return;
    int32_t count = limit - start;
    if (dest + count > len) count = len - dest;
    if (!ensureCapacity(len, len)) return;
    memmove(mutableBuffer() + dest, buffer() + start,
            (size_t)count * sizeof(uint16_t));
}

UBool UnicodeString::hasMetaData() const { return 0; }

Replaceable *UnicodeString::clone() const {
    return new UnicodeString(*this);
}

int32_t UnicodeString::getLength() const { return length(); }

uint16_t UnicodeString::getCharAt(int32_t offset) const {
    if (offset < 0 || offset >= length()) return 0xffff;
    return buffer()[offset];
}

UChar32 UnicodeString::getChar32At(int32_t offset) const {
    int32_t len = length();
    if (offset < 0 || offset >= len) return 0xffff;
    const uint16_t *buf = buffer();
    uint16_t c = buf[offset];
    if (c >= 0xd800 && c <= 0xdbff && offset + 1 < len) {
        uint16_t c2 = buf[offset + 1];
        if (c2 >= 0xdc00 && c2 <= 0xdfff) {
            return 0x10000 + ((c - 0xd800) << 10) + (c2 - 0xdc00);
        }
    }
    return c;
}

}  // namespace icu_58
