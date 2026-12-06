#pragma once

#include <stdint.h>
#include <rpc.h>

#include "tstring.h"
#include "dumper.h"
#include "firebird/impl/types_pub.h"


struct Reader
{
	int f;
	tstring fileName;
	unsigned char buffer[4 * 1024];
	unsigned char* readPoint = buffer;
	size_t dataSize = 0;
	size_t bufferOffset = 0;
	unsigned endianness = __BYTE_ORDER__;

	Reader(const tstring& name, int flags);
	~Reader();

	void readBuffer();
	size_t dataLeft();

	void readBuffer(void* buffer, size_t size);
	uint8_t getInt8();
	uint16_t getInt16();
	uint32_t getInt32();
	uint64_t getInt64();
	void dumpTo(Dumper& dumper, size_t size);
	void skip(size_t size);
	bool eof();
	size_t offset();

	uint16_t gatherInt16(const unsigned char* from) const;
	uint32_t gatherInt32(const unsigned char* from) const;
	uint64_t gatherInt64(const unsigned char* from) const;
	void gatherInt128(const unsigned char* from, FB_I128& to) const;
	// This routine returns signed value as portable_integer does
	long long gatherInt(const unsigned char* from, unsigned length) const;
	void gatherUUID(const unsigned char* from, UUID& to) const;
	float gatherFloat(const unsigned char* from) const;
};
