#define __USE_MINGW_ANSI_STDIO 1
#define __STDC_FORMAT_MACROS
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <inttypes.h>

#include <memory>
#include <map>
#include <stdexcept>

#include "charsets.h"
#include "database.h"
#include "format.h"
#include "static_exception.h"

namespace Database
{
	static const char* decodePageType(uint8_t pageType)
	{
		static constexpr const char* const typeNames[] =
		{
			"unused",
			"Header Page",
			"PIP",
			"TIP",
			"Pointer Page",
			"Data Page",
			"Index Root",
			"Index Page",
			"BLOB Page",
			"Generator Page",
			"SCN Page"
		};
		static_assert(std::size(typeNames) == Ods::pag_max + 1);

		if (pageType <= Ods::pag_max)
		{
			return typeNames[pageType];
		}
		static char buffer[20];
		sprintf(buffer, "Unknown (%u)", pageType);
		return buffer;
	}

	static const char* decodeHardware(uint8_t value)
	{
		static constexpr const char* const names[] =
		{
			"Intel/i386",
			"AMD/Intel/x64",
			"UltraSparc",
			"PowerPC",
			"PowerPC64",
			"MIPSEL",
			"MIPS",
			"ARM",
			"IA64",
			"s390",
			"s390x",
			"SH",
			"SHEB",
			"HPPA",
			"Alpha",
			"ARM64",
			"PowerPC64el",
			"M68k",
			"RiscV64",
			"MIPS64EL",
			"LOONGARCH"
		};

		if (value < std::size(names))
		{
			return names[value];
		}

		static char buffer[20];
		sprintf(buffer, "Unknown (%u)", value);
		return buffer;
	}

	static const char* decodeOS(uint8_t value)
	{
		static constexpr const char* const names[] =
		{
			"Windows",
			"Linux",
			"Darwin",
			"Solaris",
			"HPUX",
			"AIX",
			"MVS",
			"FreeBSD",
			"NetBSD"
		};

		if (value < std::size(names))
		{
			return names[value];
		}

		static char buffer[20];
		sprintf(buffer, "Unknown (%u)", value);
		return buffer;
	}

	static const char* decodeCompiler(uint8_t value)
	{
		static constexpr const char* const names[] =
		{
			"MSVC",
			"gcc",
			"xlC",
			"aCC",
			"SunStudio",
			"icc"
		};

		if (value < std::size(names))
		{
			return names[value];
		}

		static char buffer[20];
		sprintf(buffer, "Unknown (%u)", value);
		return buffer;
	}

	static const char* decodeIndexType(uint16_t value)
	{
		static constexpr const char* const names[] =
		{
			"numeric",	// 0
			"string",	// 1
			"old timestamp",	// 2
			"byte array",	// 3
			"metadata",	// 4
			"date",	// 5
			"time",	// 6
			"timestamp",	// 7
			"64 bits numeric",	// 8
			"boolean",	// 9
			"decimal",	// 10
			"time with time zone",	// 11
			"timestamp with time zone",	// 12
			"bcd"	// 13
		};
		if (value < std::size(names))
		{
			return names[value];
		}

		// Firebird starts INTL index types from 64 but always adds ridiculous offset to it.
		// Are some user-defined ttypes supposed to be negative?..
		constexpr uint16_t idx_offset_intl_range = 0x7FFF + 64;
		if (value >= idx_offset_intl_range)
		{
			const char* charsetName = getCharsetName(value - idx_offset_intl_range);
			if (charsetName != nullptr)
			{
				return charsetName;
			}
		}

		static char buffer[20];
		sprintf(buffer, "unknown (%u)", value);
		return buffer;

	}

	static const std::string decodeFlags(uint8_t pageType, uint8_t flags)
	{
		std::string result;
		bool first = true;
		const auto addName = [&](const char* name)
		{
			if (!first)
			{
				result += ',';
			}
			else
			{
				first = false;
			}
			result += name;
		};

		for (int i = 0; i < 8; ++i)
		{
			if (flags & (1 << i))
			{
				switch (pageType)
				{
				case Ods::pag_blob:
					{
						static constexpr const char* const flagNames[8] =
						{
							"pointers",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"encrypted"
						};
						addName(flagNames[i]);
						break;
					}
				case Ods::pag_index:
					{
						static constexpr const char* const flagNames[8] =
						{
							"don't gc",
							"descending",
							"unknown",
							"unknown",
							"jump info",
							"released",
							"unknown",
							"encrypted"
						};
						addName(flagNames[i]);
						break;
					}
				case Ods::pag_data:
					{
						static constexpr const char* const flagNames[8] =
						{
							"orphan",
							"full",
							"large",
							"swept",
							"secondary",
							"unknown",
							"unknown",
							"encrypted"
						};
						addName(flagNames[i]);
						break;
					}
				case Ods::pag_pointer:
					{
						static constexpr const char* const flagNames[8] =
						{
							"eof",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"encrypted"
						};
						addName(flagNames[i]);
						break;
					}
				default:
					{
						static constexpr const char* const flagNames[8] =
						{
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"unknown",
							"encrypted"
						};
						addName(flagNames[i]);
						break;
					}
				}
			}
		}

		return result;
	}

	static const std::string decodeHeaderFlags(uint16_t flags)
	{
		std::string result;
		bool first = true;
		auto addName = [&](const char* name)
		{
			if (!first)
			{
				result += ',';
			}
			else
			{
				first = false;
			}
			result += name;
		};

		if (flags & Ods::hdr_active_shadow)
		{
			addName("active shadow");
		}
		if (flags & Ods::hdr_force_write)
		{
			addName("force writes");
		}
		if (flags & Ods::hdr_crypt_process)
		{
			addName("crypt in process");
		}
		if (flags & Ods::hdr_no_reserve)
		{
			addName("no reserve");
		}
		if (flags & Ods::hdr_SQL_dialect_3)
		{
			addName("dialect 3");
		}
		if (flags & Ods::hdr_read_only)
		{
			addName("read only");
		}
		if (flags & Ods::hdr_encrypted)
		{
			addName("encrypted");
		}
		const uint16_t backupMode = flags & 0xC00;
		switch (backupMode)
		{
		case 0:
			addName("not backuping");
			break;
		case 0x400:
			addName("backup lock");
			break;
		case 0x800:
			addName("backup merge");
			break;
		default:
			addName("wrong backup mode");
			break;
		}
		const uint16_t shutdownMode = flags & 0x1080;
		switch (shutdownMode)
		{
		case 0:
			addName("online");
			break;
		case 0x80:
			addName("multi-user maintenance");
			break;
		case 0x1000:
			addName("full shutdown");
			break;
		case 0x1080:
			addName("single-user maintenance");
			break;
		default:
			addName("wrong shutdown mode");
			break;
		}
		const uint16_t replicaMode = flags & 0x6000;
		switch (replicaMode)
		{
		case 0:
			addName("master");
			break;
		case 0x2000:
			addName("read-only replica");
			break;
		case 0x4000:
			addName("read-write replica");
			break;
		default:
			addName("wrong replica mode");
			break;
		}
		if (flags & 0x8300)
		{
			addName("unknown attribute");
		}
		return result;
	}

	static const std::string decodeDPFlags(unsigned char flags)
	{
		std::string result;
		bool first = true;
		const auto addName = [&](const char* name)
		{
			if (!first)
			{
				result += ',';
			}
			else
			{
				first = false;
			}
			result += name;
		};

		for (int i = 0; i < 8; ++i)
		{
			if (flags & (1 << i))
			{
				static constexpr const char* const flagNames[8] =
				{
					"full",
					"LOB",
					"swept",
					"secondary",
					"empty",
					"reseved",
					"unknown",
					"unknown"
				};
				addName(flagNames[i]);
			}
		}
		return result;
	}

	static const std::string decodeIRTFlags(unsigned char flags)
	{
		std::string result;
		bool first = true;
		const auto addName = [&](const char* name)
		{
			if (!first)
			{
				result += ',';
			}
			else
			{
				first = false;
			}
			result += name;
		};

		for (int i = 0; i < 8; ++i)
		{
			if (flags & (1 << i))
			{
				static constexpr const char* const flagNames[8] =
				{
					"unique",
					"descending",
					"in progress",
					"foreign",
					"primary",
					"expression",
					"conditional",
					"unknown"
				};
				addName(flagNames[i]);
			}
		}
		return result;
	}

	// For common pieces among versions
	struct OdsDumper
	{
		Reader& f;
		unsigned pageSize;

		OdsDumper(Reader& file) : f(file)
		{
			// file is supposed to have first kilobyte already read and endianness set to a right value
			pageSize = f.gatherInt16(file.buffer + offsetof(Ods::header_page13, hdr_page_size));
		}
		// Just in case if some further ODS have different offset of page size
		unsigned getPageSize()
		{
			return pageSize;
		}
		void dumpHeader(const unsigned char* buffer)
		{
			printf("\tPage size\t\t%u\n", pageSize);
			uint16_t odsMajor = f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_ods_version));
			printf("\tODS version\t\t%u.%u\n", odsMajor & ~0x8000, f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_ods_minor)));
			printf("\tPAGES page\t\t%u\n", f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_PAGES)));
			printf("\tOldest transaction\t%llu\n", (unsigned long long)f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_tra_high[1])) << 32 |
																	   f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_oldest_transaction)));
			printf("\tOldest active\t\t%llu\n", (unsigned long long)f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_tra_high[2])) << 32 |
																  f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_oldest_active)));
			printf("\tOldest snapshot\t\t%llu\n", (unsigned long long)f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_tra_high[3])) << 32 |
																	f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_oldest_snapshot)));
			printf("\tNext transaction\t%llu\n", (unsigned long long)f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_tra_high[0])) << 32 |
																	 f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_next_transaction)));
			printf("\tFile sequence number\t%u\n", f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_sequence)));
			printf("\tNext attachment ID\t%llu\n", (unsigned long long)f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_att_high)) << 32 |
																  f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_attachment_id)));
			printf("\tImplementation\t\tHW=%s %s-endian OS=%s CC=%s\n", decodeHardware(buffer[offsetof(Ods::header_page13, hdr_cpu)]),
																	  (buffer[offsetof(Ods::header_page13, hdr_compatibility_flags)] & 1) ? "big" : "little",
																	  decodeOS(buffer[offsetof(Ods::header_page13, hdr_os)]),
																	  decodeCompiler(buffer[offsetof(Ods::header_page13, hdr_cc)]));
			printf("\tShadow count\t\t%u\n", f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_shadow_count)));
			printf("\tPage buffers\t\t%u\n", f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_page_buffers)));
			printf("\tNext header page\t%u\n", f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_next_page)));
			uint32_t clumpletEnd = f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_end));
			printf("\tClumplets end\t\t%u\n", clumpletEnd);
			if (clumpletEnd > pageSize)
			{
				fprintf(stderr, "Structure error: header clumplet end is beyond end of page\n");
				clumpletEnd = pageSize;
			}
			printf("\tDatabase created\t%s %s\n", formatISCDate(f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_creation_date[0]))).c_str(),
												  formatISCTime(f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_creation_date[1]))).c_str());
			uint16_t flags = f.gatherInt16(buffer + offsetof(Ods::header_page13, hdr_flags));
			printf("\tAttributes\t\t%x (%s)\n", flags, decodeHeaderFlags(flags).c_str());
			printf("\tCrypt page\t\t%u\n", f.gatherInt32(buffer + offsetof(Ods::header_page13, hdr_crypt_page)));
			printf("\tCrypt plugin\t\t\"%.32s\"\n", buffer + offsetof(Ods::header_page13, hdr_crypt_plugin));
			printf("\tVariable header data:\n");
			for (ptrdiff_t i = offsetof(Ods::header_page13, hdr_data); i < clumpletEnd; )
			{
				uint8_t clumpletType = buffer[i++];

				static constexpr uint8_t HDR_end				= 0;
				static constexpr uint8_t HDR_root_file_name		= 1;	// Original name of root file
				static constexpr uint8_t HDR_file				= 2;	// Secondary file
				static constexpr uint8_t HDR_last_page			= 3;	// Last logical page number of file
				static constexpr uint8_t HDR_sweep_interval		= 4;	// Transactions between sweeps
				static constexpr uint8_t HDR_crypt_checksum		= 5;	// Checksum of critical crypt parameters
				static constexpr uint8_t HDR_difference_file	= 6;	// Delta file that is used during backup lock
				static constexpr uint8_t HDR_backup_guid		= 7;	// GUID generated on each switch into backup mode
				static constexpr uint8_t HDR_crypt_key			= 8;	// Name of a key used to crypt database
				static constexpr uint8_t HDR_crypt_hash			= 9;	// Validator of key correctness
				static constexpr uint8_t HDR_db_guid			= 10;	// Database GUID
				static constexpr uint8_t HDR_repl_seq			= 11;	// Replication changelog sequence
				static constexpr uint8_t HDR_max				= 11;	// Maximum HDR_clump value

				static constexpr const char* const clumpletNames[] =
				{
					"End of clumplets",
					"Root file name",
					"Continuation file",
					"Last logical page",
					"Sweep interval",
					"Crypt checksum",
					"Backup differrence file",
					"Database backup GUID",
					"Encryption key name",
					"Key validator",
					"Database GUID",
					"Replication sequence"
				};
				static_assert(std::size(clumpletNames) == HDR_max + 1);

				if (clumpletType <= HDR_max)
				{
					printf("\t\t%s\t", clumpletNames[clumpletType]);
				}
				else
				{
					printf("Unknown clumplet %u", clumpletType);
				}
				if (clumpletType != HDR_end)
				{
					if (i >= clumpletEnd)
					{
						fprintf(stderr, "Incomplete header clumplet\n");
					}
					else
					{
						uint8_t length = buffer[i++];
						if (clumpletEnd - i < length)
						{
							fprintf(stderr, "Structure error: length of clumplet value %u is bigger that data in buffer %tu\n", length, clumpletEnd - i);
						}
						else
						{
							// Print the value
							switch (clumpletType)
							{
							case HDR_root_file_name:
							case HDR_file:
							case HDR_crypt_checksum:
							case HDR_difference_file:
							case HDR_crypt_key:
							case HDR_crypt_hash:
								{
									printf("\"%.*s\"", length, buffer + i);
									break;
								}
							case HDR_last_page:
							case HDR_sweep_interval:
							case HDR_repl_seq:
								{
									printf("%llu", f.gatherInt(buffer + i, length));
									break;
								}
							case HDR_backup_guid:
							case HDR_db_guid:
								{
									if (length != sizeof(UUID))
									{
										fprintf(stderr, "Size of backup UUID is %u, not 16\n", length);
									}
									else
									{
										UUID uuid;
										f.gatherUUID(buffer + i, uuid);
										printf("{%08X-%04hX-%04hX-%02X%02X-%02X%02X%02X%02X%02X%02X}",
												(unsigned)uuid.Data1,
												uuid.Data2,
												uuid.Data3,
												uuid.Data4[0], uuid.Data4[1], uuid.Data4[2],
												uuid.Data4[3], uuid.Data4[4], uuid.Data4[5],
												uuid.Data4[6], uuid.Data4[7]);
									}

								}
							}
							i += length;
						}
					}
				}
				printf("\n");
				if (clumpletType == HDR_end)
				{
					break;
				}
			}
		}

		struct page_inv_page
		{
			Ods::pag pip_header;
			uint32_t pip_min;				// Lowest (possible) free page
			uint32_t pip_extent;			// Lowest free extent
			uint32_t pip_used;				// Number of pages allocated from this PIP page
			uint8_t pip_bits[1];			// Bitmap of allocated pages
		};
		void dumpPIP(const unsigned char* buffer)
		{
			static unsigned pipSequence = 0;
			static const unsigned bytes = pageSize - offsetof(page_inv_page, pip_bits);
			static const unsigned bits = bytes * 8;
			printf("\tSequence\t%u\n", pipSequence);
			printf("\tLowest free Page\t%u\n", f.gatherInt32(buffer + offsetof(page_inv_page, pip_min) + pipSequence * bits));
			printf("\tLowest free extent\t%u\n", f.gatherInt32(buffer + offsetof(page_inv_page, pip_extent) + pipSequence * bits));
			printf("\tAllocated pages\t\t%u\n", f.gatherInt32(buffer + offsetof(page_inv_page, pip_used)));
			printf("\tAllocation map (U - Used, F - Free):");
			for (unsigned i = 0, col = 0; i < bytes; ++i)
			{
				if (col == 0)
				{
					printf("\n\t%10u: ", pipSequence * bits + i * 8);
				}
				const unsigned char byte = *(buffer + offsetof(page_inv_page, pip_bits) + i);
				for (int bit = 0; bit < 8; ++bit)
				{
					if (byte & (1 << bit))
					{
						printf("F");
					}
					else
					{
						printf("U");
					}
				}
				if (++col > 7)
				{
					col = 0;
				}
			}
			printf("\n");
		}

		struct scns_page
		{
			Ods::pag scn_header;
			uint32_t scn_sequence;			// Sequence number in page space
			uint32_t scn_pages[1];			// SCN's vector
		};
		void dumpSCN(const unsigned char* buffer)
		{
			uint32_t sequence = f.gatherInt32(buffer + offsetof(scns_page, scn_sequence));
			printf("\tSequence\t%u\n", sequence);
			printf("\tSCN list:");
			static const unsigned scns = (pageSize - offsetof(scns_page, scn_pages)) / sizeof(uint32_t);
			const unsigned char* p = buffer + offsetof(scns_page, scn_pages);
			for (unsigned i = 0, col = 0; i < scns; ++i)
			{
				if (col == 0)
				{
					printf("\n\t%10u: ", sequence * scns + i);
				}
				printf("%10u", f.gatherInt32(p));
				p += sizeof(uint32_t);
				if (++col > 5)
				{
					col = 0;
				}
			}
			printf("\n");
		}

		struct pointer_page
		{
			Ods::pag ppg_header;
			uint32_t ppg_sequence;		// Sequence number in relation
			uint32_t ppg_next;			// Next pointer page in relation
			uint16_t ppg_count;			// Number of slots active
			uint16_t ppg_relation;		// Relation id
			uint16_t ppg_min_space;		// Lowest slot with space available
			uint32_t ppg_page[1];		// Data page vector
		};
		void dumpPP(const unsigned char* buffer)
		{
			// Because number of bits in page flags is 8, there is no need to count bits af Firebird does, just count bytes
			static const unsigned maxCount = ((pageSize - offsetof(pointer_page, ppg_page)) / (sizeof(uint32_t) + 1)) & (~7);

			printf("\tSequence\t%u\n", f.gatherInt32(buffer + offsetof(pointer_page, ppg_sequence)));
			printf("\tNext PP\t%u\n", f.gatherInt32(buffer + offsetof(pointer_page, ppg_next)));
			uint32_t count = f.gatherInt16(buffer + offsetof(pointer_page, ppg_count));
			printf("\tActive slots\t%u/%u\n", count, maxCount);
			if (count > maxCount)
			{
				fprintf(stderr, "Number of used slots on pointer page %u is %u that is bigger than allowed %u\n", f.gatherInt32(buffer + offsetof(pointer_page, ppg_header.pag_pageno)), count, maxCount);
				count = maxCount;
			}
			printf("\tRelation ID\t%u\n", f.gatherInt16(buffer + offsetof(pointer_page, ppg_relation)));
			printf("\tFirst slot with space\t%u\n", f.gatherInt16(buffer + offsetof(pointer_page, ppg_min_space)));

			// Flags are gathered at the end, right after array of page numbers
			const unsigned char* flags = buffer + offsetof(pointer_page, ppg_page) + maxCount * sizeof(uint32_t);
			for (unsigned i = 0; i < count; ++i)
			{
				printf("\t%5u:\t%u, flags %u (%s)\n", i, f.gatherInt32(buffer + offsetof(pointer_page, ppg_page) + i * sizeof(uint32_t)), flags[i], decodeDPFlags(flags[i]).c_str());
			}
		}

		struct index_root_page
		{
			Ods::pag irt_header;
			uint16_t irt_relation;			// relation id (for consistency)
			uint16_t irt_count;				// Number of indices
			struct irt_repeat
			{
				uint32_t irt_root;				// page number of index root if irt_in_progress is NOT set, or
												// highest 32 bit of transaction if irt_in_progress is set
				uint32_t irt_transaction;		// transaction in progress (lowest 32 bits)

				uint16_t irt_desc;				// offset to key descriptions
				uint8_t irt_keys;				// number of keys in index
				uint8_t irt_flags;

			} irt_rpt[1];

			struct irtd
			{
				uint16_t irtd_field;
				uint16_t irtd_itype;
				float irtd_selectivity;
			};
		};
		static constexpr uint16_t irt_unique		= 1;
		static constexpr uint16_t irt_descending	= 2;
		static constexpr uint16_t irt_in_progress	= 4;
		static constexpr uint16_t irt_foreign		= 8;
		static constexpr uint16_t irt_primary		= 16;
		static constexpr uint16_t irt_expression	= 32;
		static constexpr uint16_t irt_condition		= 64;
		void dumpIndexRoot(const unsigned char* buffer)
		{
			printf("\tRelation ID\t%u\n", f.gatherInt16(buffer + offsetof(index_root_page, irt_relation)));
			unsigned count = f.gatherInt16(buffer + offsetof(index_root_page, irt_count));
			printf("\tNumber of indices\t%u\n", count);
			for (unsigned i = 0; i < count; ++i)
			{
				unsigned long long transaction = f.gatherInt32(buffer + offsetof(index_root_page, irt_rpt) + i * sizeof(index_root_page::irt_repeat) + offsetof(index_root_page::irt_repeat, irt_transaction));
				unsigned root = f.gatherInt32(buffer + offsetof(index_root_page, irt_rpt) + i * sizeof(index_root_page::irt_repeat) + offsetof(index_root_page::irt_repeat, irt_root));
				uint8_t flags = buffer[offsetof(index_root_page, irt_rpt) + i * sizeof(index_root_page::irt_repeat) + offsetof(index_root_page::irt_repeat, irt_flags)];
				printf("\t%5u:\tFlags\t%u (%s)\n", i, flags, decodeIRTFlags(flags).c_str());
				if (flags & irt_in_progress)
				{
					printf("\t\tTransaction\t%llu\n", transaction);
				}
				else
				{
					printf("\t\tRoot page\t%u\n", root);
				}
				unsigned keys = buffer[offsetof(index_root_page, irt_rpt) + i * sizeof(index_root_page::irt_repeat) + offsetof(index_root_page::irt_repeat, irt_keys)];
				unsigned offset = f.gatherInt16(buffer + offsetof(index_root_page, irt_rpt) + i * sizeof(index_root_page::irt_repeat) + offsetof(index_root_page::irt_repeat, irt_desc));
				printf("\t\tNumber of keys\t%u, offset %u\n", keys, offset);

				for (unsigned k = 0; k < keys; ++k)
				{
					const unsigned char* descriptor = buffer + offset;
					unsigned type = f.gatherInt16(descriptor + offsetof(index_root_page::irtd, irtd_itype));
					printf("\t\t%5u\tfield %u, type %u (%s), selectivity %f\n", k, f.gatherInt16(descriptor + offsetof(index_root_page::irtd, irtd_field)),
								type, decodeIndexType(type), f.gatherFloat(descriptor + offsetof(index_root_page::irtd, irtd_selectivity)));
				}
			}
		}
	};

	// Specific to Firebird 5 ODS 13
	struct Ods13: public OdsDumper
	{
		using OdsDumper::OdsDumper;
	};

	void dumpIt(Reader& file)
	{
		struct stat64 st{};
		if (fstat64(file.f, &st) == -1)
		{
			fprintf(stderr, "fstat error %u\n", errno);
		}
		printf("Firebird database %s, length %llu\n", to_string(file.fileName).c_str(), (unsigned long long)st.st_size);

		// Sanity checks
		if (file.buffer[offsetof(Ods::pag, pag_type)] != Ods::pag_header)
		{
			throw static_exception("First page is not a header page");
		}
		// These calls to gatherInt are safe even if endianness is not detected yet because zero value has a symmetric layout
		if (file.gatherInt32(file.buffer + offsetof(Ods::pag, pag_pageno)) != 0)
		{
			throw static_exception("Wrong page number of a header page");
		}
		if (file.gatherInt32(file.buffer + offsetof(Ods::pag, pag_generation)) == 0)
		{
			throw static_exception("First page was not ever written");
		}

		// Get endianness from compatibility flag. It must be more reliable than to derive it from major ODS number value
		file.endianness = (file.buffer[offsetof(Ods::header_page13, hdr_compatibility_flags)] & 1) ? __ORDER_BIG_ENDIAN__ : __ORDER_LITTLE_ENDIAN__;

		uint16_t ods = file.gatherInt16(file.buffer + offsetof(Ods::header_page13, hdr_ods_version));
		if ((ods & 0xFF00) != 0x8000) // Check whole high byte, just in case
		{
			throw static_exception("Not a Firebird database");
		}
		ods &= ~0x8000;

		std::unique_ptr<OdsDumper> dumper;
		switch (ods)
		{
		case 13:
			dumper.reset(new Ods13(file));
			break;
		default:
			fprintf(stderr, "Warning: unsupported ODS %u found, output may be incorrect\n", ods);
			dumper.reset(new OdsDumper(file));
			break;
		}

		unsigned pageSize = dumper->getPageSize();
		// Another sanity check
		if ((pageSize & (pageSize - 1)) != 0)
		{
			throw std::runtime_error(std::string("Page size ") + std::to_string(pageSize) + " is invalid (must be a power of two)");
		}

		// Now we have enough info to go through whole database dumping every single page
		std::unique_ptr<unsigned char[]> buffer(new unsigned char[pageSize]);
		unsigned realPageNumber = 0;
		// This map is ordered to produce ordered stats without further sort.
		// Though perhaps unordered_map + sort could be faster.
		std::map<uint8_t, unsigned> stats;

		while (!file.eof())
		{
			file.readBuffer(buffer.get(), pageSize);

			// Dump header
			const unsigned char* p = buffer.get(); // Just for convenience
			const uint8_t pageType = p[offsetof(Ods::pag, pag_type)];
			const uint8_t flags = p[offsetof(Ods::pag, pag_flags)];
			printf("Page %u (%u), type %s, flags %x (%s), written %u times, SCN %u\n",
					realPageNumber, file.gatherInt32(p + offsetof(Ods::pag, pag_pageno)),
					decodePageType(pageType),
					flags, decodeFlags(pageType, flags).c_str(),
					file.gatherInt32(p + offsetof(Ods::pag, pag_generation)),
					file.gatherInt32(p + offsetof(Ods::pag, pag_scn)));

			stats[pageType]++;

			if ((flags & Ods::hdr_encrypted) == 0)
			{
				// Therre is no way to dump content of encrypted pages so far
				switch (pageType)
				{
				case Ods::pag_header:
					{
						dumper->dumpHeader(buffer.get());
						break;
					}
				case Ods::pag_pages:
					{
						dumper->dumpPIP(buffer.get());
						break;
					}
				case Ods::pag_scns:
					{
						dumper->dumpSCN(buffer.get());
						break;
					}
				case Ods::pag_pointer:
					{
						dumper->dumpPP(buffer.get());
						break;
					}
				case Ods::pag_root:
					{
						dumper->dumpIndexRoot(buffer.get());
						break;
					}
				default:
					break;
				}
			}

			++realPageNumber;
		}

		printf("\nSummary:\n");
		for (const auto& itr : stats)
		{
			printf("\t%s: %u (%0.2f%%, %0.2fmb)\n", decodePageType(itr.first), itr.second, itr.second * 100.0 / realPageNumber, itr.second / (1024.0 * 1024.0) * pageSize);
		}
	}
}
