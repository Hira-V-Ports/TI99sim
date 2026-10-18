// glue.cpp -- the TI-99/4A around ti99sim's chips, for Hira-V (Hira-V; not
// part of ti99sim). It takes the place of ti99sim's SDL frontend
// (src/sdl/: ti994a-sdl, tms9918a-sdl, tms9919-sdl) and of its cartridge files
// (cartridge.cpp: .ctg, made by its own tools): the frontend reads V9t9's ROM
// and module files and hands their bytes over (hirav/ti99_api.h).
//
//   - cHiravCartridge: the console (ROM, GROMs 0-2, the 32K memory expansion)
//     and the cartridge in the slot, as memory regions the machine maps.
//   - cHiravTMS9918A: the VDP's picture, drawn whole at the retrace from video
//     memory into colour numbers (ti99sim's VDP keeps the registers and memory
//     and works out the sprites' limits; its SDL subclass draws).
//   - cHiravTMS9919: the sound chip's three tones and noise, made at 48 kHz.
//   - cHiravTI994A: the machine, run a display frame (50000 cycles) at a time
//     by HiravRun (opcodes.cpp); the sound and speech are made against the
//     CPU's clock -- up to the moment of each write to either, and to the end
//     of the frame -- so the speech chip's FIFO drains as the CPU fills it.
#include <cstring>
#include <cstdint>
#include <string>
#include <list>
#include "common.hpp"
#include "cBaseObject.hpp"
#include "icartridge.hpp"
#include "ti994a.hpp"
#include "tms9900.hpp"
#include "tms9901.hpp"
#include "tms9918a.hpp"
#include "tms9919.hpp"
#include "tms5220.hpp"
#include "opcodes.hpp"
#include "memory.hpp"
#include "ti99_api.h"

static_assert( int( TI99_K_MAX ) == int( VK_MAX ) && int( TI99_K_Z ) == int( VK_Z ) && int( TI99_K_ALPHA_LOCK ) == int( VK_CAPSLOCK ),
               "TI99_K_* is VIRTUAL_KEY_E" );

// What the core reaches for by name.
int verbose = 0;							// tms5220.cpp: how much it says
const UINT8 *hirav_speech_rom = nullptr;	// tms5220.cpp (Hira-V): the speech ROM, read at construction

static void (*s_log)( const char * ) = nullptr;
extern void (*hirav_compat_log)( const char * );	// compat.cpp: fprintf's destination

namespace {

constexpr int kSampleRate = 48000;
constexpr int kFrameRate = 60;

// ---------------------------------------------------------------------------
//  Memory: the console and the cartridge
// ---------------------------------------------------------------------------
class cHiravCartridge :
	public virtual cBaseObject,
	public virtual iCartridge
{
	std::string     m_Title;
	UINT16          m_CRU;
	sMemoryRegion   m_Cpu[ NUM_ROM_BANKS ];		// 4 KiB each, >0000->FFFF
	sMemoryRegion   m_Grom[ NUM_GROM_BANKS ];	// 8 KiB each

	static void Clear( sMemoryRegion &region )
	{
		region.NumBanks = 0;
		region.CurBank = region.Bank;
		for( auto &bank : region.Bank )
		{
			bank.Type = BANK_ROM;
			bank.Flags = 0;
			bank.Data = nullptr;
		}
	}

	static bool Fill( sMemoryRegion &region, int bank, size_t size, const UINT8 *data, size_t length, BANK_TYPE_E type )
	{
		UINT8 *mem = new UINT8[ size ];
		if( mem == nullptr )
		{
			return false;
		}
		memset( mem, 0, size );
		if( data != nullptr )
		{
			memcpy( mem, data, length < size ? length : size );
		}
		delete [] region.Bank[ bank ].Data;
		region.Bank[ bank ].Type  = type;
		region.Bank[ bank ].Flags = ( type == BANK_ROM ) ? FLAG_READ_ONLY : 0;
		region.Bank[ bank ].Data  = mem;
		if( region.NumBanks <= bank )
		{
			region.NumBanks = bank + 1;
		}
		return true;
	}

public:

	explicit cHiravCartridge( const char *title ) :
		cBaseObject( "cHiravCartridge" ),
		m_Title( title ),
		m_CRU( 0 )
	{
		for( auto &region : m_Cpu ) Clear( region );
		for( auto &region : m_Grom ) Clear( region );
	}

	~cHiravCartridge( ) override
	{
		for( auto &region : m_Cpu ) for( auto &bank : region.Bank ) delete [] bank.Data;
		for( auto &region : m_Grom ) for( auto &bank : region.Bank ) delete [] bank.Data;
	}

	// CPU memory at `address` (a multiple of 4 KiB), `length` bytes of `data`
	// (null: zeros) into bank `bank` of each 4 KiB region it covers.
	bool AddCpu( ADDRESS address, int bank, const UINT8 *data, size_t length, size_t span, BANK_TYPE_E type )
	{
		for( size_t at = 0; at < span; at += ROM_BANK_SIZE )
		{
			size_t left = ( data && at < length ) ? length - at : 0;
			if( !Fill( m_Cpu[( address + at ) / ROM_BANK_SIZE ], bank, ROM_BANK_SIZE, data ? data + ( at < length ? at : 0 ) : nullptr, left, type ))
			{
				return false;
			}
		}
		return true;
	}

	// GROMs from GROM `first` (8 KiB each), from `length` bytes of `data`.
	bool AddGrom( int first, const UINT8 *data, size_t length )
	{
		for( size_t at = 0; at < length && first < NUM_GROM_BANKS; at += GROM_BANK_SIZE, first++ )
		{
			if( !Fill( m_Grom[ first ], 0, GROM_BANK_SIZE, data + at, length - at, BANK_ROM ))
			{
				return false;
			}
		}
		return true;
	}

	// iBaseObject
	const void *GetInterface( const std::string &name ) const override
	{
		if( name == "iCartridge" )
		{
			return static_cast<const iCartridge *>( this );
		}
		return cBaseObject::GetInterface( name );
	}

	// iCartridge
	const char *GetFileName( ) const override				{ return ""; }
	void SetTitle( const char *title ) override				{ m_Title = title; }
	const char *GetTitle( ) const override					{ return m_Title.c_str( ); }
	void SetCRU( UINT16 cru ) override						{ m_CRU = cru; }
	UINT16 GetCRU( ) const override							{ return m_CRU; }
	std::string sha1( ) const override						{ return std::string( ); }
	std::string GetDescriptor( ) const override				{ return m_Title; }
	void SetFeature( const char *, const char * ) override	{ }
	const char *GetFeature( const char * ) const override	{ return nullptr; }
	std::list<std::string> GetFeatures( ) const override	{ return std::list<std::string>( ); }
	sMemoryRegion *GetCpuMemory( size_t index ) override	{ return m_Cpu + index; }
	sMemoryRegion *GetGromMemory( size_t index ) override	{ return m_Grom + index; }
	void PrintInfo( FILE * ) const override					{ }
	bool LoadImage( const char * ) override					{ return false; }
	bool SaveImage( const char * ) override					{ return false; }

	bool IsValid( ) const override
	{
		for( auto &region : m_Cpu ) if( region.NumBanks ) return true;
		for( auto &region : m_Grom ) if( region.NumBanks ) return true;
		return false;
	}
};

// ---------------------------------------------------------------------------
//  The picture
// ---------------------------------------------------------------------------
// ti99sim's first palette (src/sdl/main.cpp, ColorTable[ 0 ]), 0xAABBGGRR.
#define RGB( r, g, b )	( 0xFF000000u | (( b ) << 16 ) | (( g ) << 8 ) | ( r ))
const uint32_t kPalette[ 16 ] =
{
	RGB( 0x00, 0x00, 0x00 ), RGB( 0x00, 0x00, 0x00 ), RGB( 0x48, 0x9C, 0x08 ), RGB( 0x70, 0xBF, 0x88 ),
	RGB( 0x28, 0x3C, 0x8A ), RGB( 0x50, 0x6C, 0xCF ), RGB( 0xD0, 0x48, 0x00 ), RGB( 0x00, 0xCC, 0xFF ),
	RGB( 0xD0, 0x58, 0x28 ), RGB( 0xFF, 0xA0, 0x40 ), RGB( 0xFC, 0xF0, 0x50 ), RGB( 0xFF, 0xFF, 0x80 ),
	RGB( 0x00, 0x80, 0x00 ), RGB( 0xCD, 0x58, 0xCD ), RGB( 0xE0, 0xE0, 0xE0 ), RGB( 0xFF, 0xFF, 0xFF ),
};
#undef RGB

class cHiravTMS9918A :
	public cTMS9918A
{
public:

	cHiravTMS9918A( ) :
		cBaseObject( "cHiravTMS9918A" ),
		cTMS9918A( kFrameRate )
	{
	}

	// The whole picture, from video memory as it is now: what the screen shows
	// at the retrace. Colour 0 (transparent) is the backdrop, and a backdrop
	// of 0 is black, as ti99sim's own picture has them.
	void Draw( UINT8 *out )
	{
		const UINT8 backdrop = ( m_Register[ 7 ] & 0x0F ) ? ( m_Register[ 7 ] & 0x0F ) : TI_BLACK;
		memset( out, backdrop, TI99_W * TI99_H );
		if( BlankEnabled( ))
		{
			return;
		}

		const UINT8 *mem = m_Memory;
		const int mode = m_Mode;
		const bool text = ( mode & VDP_M1 ) != 0;

		for( int y = 0; y < VDP_HEIGHT; y++ )
		{
			UINT8 *line = out + ( TI99_BORDER_Y + y ) * TI99_W + TI99_BORDER_X;
			const int row = y >> 3, sub = y & 7;

			if(( mode & VDP_MODE_ILLEGAL ) == VDP_MODE_ILLEGAL )
			{
				// M1 and M2 together: ti99sim's picture -- 40 columns of 4
				// foreground and 2 background pixels
				const UINT8 fg = colour( m_Register[ 7 ] >> 4, backdrop ), bg = backdrop;
				for( int x = 0; x < 40 * 6; x++ )
				{
					line[ 8 + x ] = ( x % 6 < 4 ) ? fg : bg;
				}
			}
			else if( text )
			{
				// 40 x 24 characters, 6 x 8 pixels: the pattern's left 6 bits,
				// in register 7's colours, in an 8-pixel border each side
				const UINT8 fg = colour( m_Register[ 7 ] >> 4, backdrop ), bg = backdrop;
				const UINT8 *names = mem + m_ImageTableIndex + row * 40;
				for( int c = 0; c < 40; c++ )
				{
					const UINT8 bits = mem[( m_PatternTableIndex + names[ c ] * 8 + sub ) & 0x3FFF ];
					UINT8 *p = line + 8 + c * 6;
					for( int b = 0; b < 6; b++ )
					{
						p[ b ] = ( bits & ( 0x80 >> b )) ? fg : bg;
					}
				}
			}
			else if( mode & VDP_M2 )
			{
				// Multicolour: each name a 2 x 2 block of 4 x 4 pixel squares,
				// coloured by its pattern's bytes (two a row of squares)
				const UINT8 *names = mem + m_ImageTableIndex + row * 32;
				for( int c = 0; c < 32; c++ )
				{
					const UINT8 colours = mem[( m_PatternTableIndex + names[ c ] * 8 + ( row & 3 ) * 2 + ( sub >> 2 )) & 0x3FFF ];
					const UINT8 left = colour( colours >> 4, backdrop ), right = colour( colours & 0x0F, backdrop );
					UINT8 *p = line + c * 8;
					p[ 0 ] = p[ 1 ] = p[ 2 ] = p[ 3 ] = left;
					p[ 4 ] = p[ 5 ] = p[ 6 ] = p[ 7 ] = right;
				}
			}
			else
			{
				// Graphics I (a colour a group of 8 names) and II (the bitmap: a
				// pattern and a colour byte a pixel row, each third of the
				// screen its own 256 names, through the tables' masks)
				const bool bitmap = ( mode & VDP_M3 ) != 0;
				const UINT8 *names = mem + m_ImageTableIndex + row * 32;
				const int third = bitmap ? ( y >> 6 ) << 8 : 0;
				for( int c = 0; c < 32; c++ )
				{
					UINT8 bits, colours;
					if( bitmap )
					{
						const int ch = third + names[ c ];
						bits    = mem[( m_PatternTableIndex + ( ch & m_PatternTableMask ) * 8 + sub ) & 0x3FFF ];
						colours = mem[( m_ColorTableIndex + ( ch & m_ColorTableMask ) * 8 + sub ) & 0x3FFF ];
					}
					else
					{
						bits    = mem[( m_PatternTableIndex + names[ c ] * 8 + sub ) & 0x3FFF ];
						colours = mem[( m_ColorTableIndex + ( names[ c ] >> 3 )) & 0x3FFF ];
					}
					const UINT8 fg = colour( colours >> 4, backdrop ), bg = colour( colours & 0x0F, backdrop );
					UINT8 *p = line + c * 8;
					for( int b = 0; b < 8; b++ )
					{
						p[ b ] = ( bits & ( 0x80 >> b )) ? fg : bg;
					}
				}
			}

			if( !text )
			{
				Sprites( line, y );
			}
		}
	}

private:

	static UINT8 colour( int c, UINT8 backdrop )	{ return c ? UINT8( c ) : backdrop; }

	// The sprites on line y, sprite 0 on top, those past the fourth on a line
	// (ti99sim's m_MaxSprite, worked out at the retrace) not drawn.
	void Sprites( UINT8 *line, int y )
	{
		const sSpriteAttributeEntry *sprite = reinterpret_cast<const sSpriteAttributeEntry *>( m_Memory + m_SpriteAttrTableIndex );
		const UINT8 *patterns = m_Memory + m_SpriteDescTableIndex;
		const bool large = m_Register[ 1 ] & VDP_SPRITE_SIZE, magnify = m_Register[ 1 ] & VDP_SPRITE_MAGNIFY;
		const int dots = large ? 16 : 8;					// the pattern's size
		const int size = magnify ? 2 * dots : dots;			// on the screen
		UINT32 drawn[ VDP_WIDTH / 32 ] = { };				// pixels a higher sprite has

		for( int i = 0; i < 32; i++ )
		{
			if( sprite[ i ].posY == 0xD0 )
			{
				break;
			}
			if( i > m_MaxSprite[ y ] )
			{
				break;
			}
			const int dy = UINT8( y - ( sprite[ i ].posY + 1 ));
			if( dy >= size )
			{
				continue;
			}
			const UINT8 c = sprite[ i ].earlyClock & 0x0F;
			if( c == 0 )
			{
				continue;
			}
			const int prow = magnify ? dy >> 1 : dy;
			const UINT8 *pat = patterns + ( large ? ( sprite[ i ].patternIndex & 0xFC ) : sprite[ i ].patternIndex ) * 8;
			UINT32 bits = UINT32( pat[ prow ] ) << 8;
			if( large )
			{
				bits |= pat[ prow + 16 ];
			}
			int x0 = sprite[ i ].posX - (( sprite[ i ].earlyClock & 0x80 ) ? 32 : 0);
			for( int k = 0; k < size; k++ )
			{
				const int x = x0 + k;
				if( x < 0 )
				{
					continue;
				}
				if( x >= VDP_WIDTH )
				{
					break;
				}
				const int dot = magnify ? k >> 1 : k;
				if(( bits & ( 0x8000u >> dot )) && !( drawn[ x >> 5 ] & ( 1u << ( x & 31 ))))
				{
					drawn[ x >> 5 ] |= 1u << ( x & 31 );
					line[ x ] = c;
				}
			}
		}
	}
};

// ---------------------------------------------------------------------------
//  The sound
// ---------------------------------------------------------------------------
// The TMS9919 (SN94624): three square waves and a noise generator, each a
// counter of the chip's clock / 16 that turns its output over at the count
// the CPU set (ti99sim's cTMS9919 keeps those as m_Frequency = count * 32).
// Each 48 kHz sample is the average of the output over its time, so a tone
// above the sample rate's reach comes out as its level, not as a whine. The
// noise generator is ti99sim's (from MESS): a shift register stepped each time
// the noise counter runs out, the output turned over when a 1 falls out.
class cHiravTMS9919 :
	public cTMS9919
{
	static constexpr UINT32 kClock = 3579545;
	static constexpr INT32 kStep = INT32(( UINT64( kClock ) << 16 ) / ( 16ull * kSampleRate ));	// counter ticks a sample, 16.16
	static constexpr int NOISE_RESET = 0x00F35, NOISE_WHITE_GENERATOR = 0x12000, NOISE_PERIODIC_GENERATOR = 0x08000;

	int     m_Volume[ 16 ];			// ti99sim's: 2 dB a step, loudest a quarter of full scale, 15 silent
	INT32   m_Count[ 4 ];			// 16.16 ticks left before the output turns over
	int     m_Sign[ 4 ];			// the output, +1 or -1
	int     m_ShiftRegister;

public:

	cHiravTMS9919( ) :
		cBaseObject( "cHiravTMS9919" ),
		m_Volume( ),
		m_Count( ),
		m_Sign{ 1, 1, 1, 1 },
		m_ShiftRegister( NOISE_RESET )
	{
		// 32768/4 for the loudest, each step 2 dB down (ti99sim's table, made
		// without float: 1/1.258925412 is 52057/65536)
		INT64 volume = 32768 / 4;
		for( int i = 0; i < 15; i++ )
		{
			m_Volume[ i ] = int( volume );
			volume = ( volume * 52057 + 32768 ) >> 16;
		}
		m_Volume[ 15 ] = 0;
	}

	int GetPlaybackFrequency( ) override { return kSampleRate; }

	// n samples, written over what is in `out`.
	void Render( INT16 *out, int n )
	{
		for( int i = 0; i < n; i++ )
		{
			INT32 sum = 0;
			for( int v = 0; v < 4; v++ )
			{
				const INT32 period = INT32( m_Frequency[ v ] / 32 ) << 16;
				if( period == 0 )
				{
					continue;
				}
				INT32 acc = 0, left = kStep;
				while( m_Count[ v ] <= left )
				{
					acc += m_Sign[ v ] * m_Count[ v ];
					left -= m_Count[ v ];
					m_Count[ v ] = period;
					Turn( v );
				}
				acc += m_Sign[ v ] * left;
				m_Count[ v ] -= left;
				// acc / 8 keeps the product in 32 bits (and divides without
				// libgcc): 38182 x 8192, four of them, is under 2^31
				sum += ( acc >> 3 ) * m_Volume[ m_Attenuation[ v ] & 0x0F ];
			}
			sum /= kStep >> 3;
			out[ i ] = INT16( sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum );
		}
	}

protected:

	void SetNoise( uint8_t color, uint8_t type ) override
	{
		const bool reset = color != m_NoiseColor;		// the shift register starts over on a new colour
		cTMS9919::SetNoise( color, type );
		if( reset )
		{
			m_ShiftRegister = NOISE_RESET;
		}
	}

private:

	void Turn( int v )
	{
		if( v < 3 )
		{
			m_Sign[ v ] = -m_Sign[ v ];
			return;
		}
		if( m_ShiftRegister & 1 )
		{
			m_ShiftRegister ^= ( m_NoiseColor == NOISE_WHITE ) ? NOISE_WHITE_GENERATOR : NOISE_PERIODIC_GENERATOR;
			if( m_ShiftRegister == 0 )
			{
				m_ShiftRegister = NOISE_RESET;
			}
			m_Sign[ v ] = -m_Sign[ v ];
		}
		m_ShiftRegister >>= 1;
	}
};

// ---------------------------------------------------------------------------
//  The machine
// ---------------------------------------------------------------------------
class cHiravTI994A :
	public cTI994A
{
	cHiravTMS9918A *m_Picture;
	cHiravTMS9919  *m_Sound;
	iTMS5220       *m_Speech;
	UINT32          m_FrameStart;
	UINT32          m_FrameCycles;
	INT16          *m_Audio;
	int             m_AudioLength;
	int             m_AudioMade;

public:

	cHiravTI994A( iCartridge *console, cHiravTMS9918A *vdp, cHiravTMS9919 *sound, iTMS5220 *speech ) :
		cBaseObject( "cHiravTI994A" ),
		cTI994A( console, vdp, sound, speech ),
		m_Picture( vdp ),
		m_Sound( sound ),
		m_Speech( speech ),
		m_FrameStart( 0 ),
		m_FrameCycles( m_ClockSpeed / kFrameRate ),
		m_Audio( nullptr ),
		m_AudioLength( 0 ),
		m_AudioMade( 0 )
	{
	}

	iTMS9901 *PIC( ) const					{ return m_PIC; }
	cHiravTMS9918A *Picture( ) const		{ return m_Picture; }
	UINT32 ClockSpeed( ) const				{ return m_ClockSpeed; }

	void Frame( INT16 *audio, int n )
	{
		m_Audio = audio;
		m_AudioLength = n;
		m_AudioMade = 0;
		m_FrameStart = m_CPU->GetClocks( );
		HiravRun( m_FrameStart + m_FrameCycles );
		Sound( m_AudioLength );
		m_Audio = nullptr;
		// The retrace: the VDP's status and interrupt, the sprites' limits; the
		// picture is what video memory holds now.
		cTI994A::VideoRetrace( );
	}

protected:

	// The 9901's timer, and anything else ti99sim does every 256 instructions:
	// the retrace is the frame loop's (Frame), not the CPU clock's.
	void TimerHookProc( UINT32 ) override { }

	UINT8 SoundBreakPoint( ADDRESS address, UINT8 data ) override
	{
		CatchUp( );
		return cTI994A::SoundBreakPoint( address, data );
	}

	UINT8 SpeechWriteBreakPoint( ADDRESS address, UINT8 data ) override
	{
		CatchUp( );
		return cTI994A::SpeechWriteBreakPoint( address, data );
	}

	UINT8 SpeechReadBreakPoint( ADDRESS address, UINT8 data ) override
	{
		CatchUp( );
		return cTI994A::SpeechReadBreakPoint( address, data );
	}

	// The speech chip stalls the CPU while its FIFO is full (ti99sim's
	// StoreDataFIFO): the stall's time passes for the sound too.
	bool Sleep( int cycles, UINT32 timeout ) override
	{
		cTI994A::Sleep( cycles, timeout );
		CatchUp( );
		return false;
	}

private:

	// The sound and speech up to the CPU's clock now.
	void CatchUp( )
	{
		if( m_Audio == nullptr )
		{
			return;
		}
		const UINT32 elapsed = m_CPU->GetClocks( ) - m_FrameStart;
		// 32-bit: a frame's cycles (50000, a little over at the end) times its
		// samples (800) is far under 2^32
		const int due = int(( elapsed * UINT32( m_AudioLength )) / m_FrameCycles );
		Sound( due < m_AudioLength ? due : m_AudioLength );
	}

	void Sound( int upTo )
	{
		if( upTo <= m_AudioMade )
		{
			return;
		}
		INT16 *at = m_Audio + m_AudioMade;
		const int n = upTo - m_AudioMade;
		m_Sound->Render( at, n );
		if( m_Speech != nullptr )
		{
			m_Speech->AudioCallback( at, n );
		}
		m_AudioMade = upTo;
	}
};

cHiravTI994A   *s_Machine = nullptr;
cHiravCartridge *s_Console = nullptr;
cHiravCartridge *s_Cartridge = nullptr;
UINT8          *s_Bitmap = new UINT8[ TI99_W * TI99_H ]( );	// the heap: not 63 KiB of zeros in the image

// ti99_autostart: when its two keys go down (frames from power-on; the title
// screen is up by frame 40, the menu a few frames after its key).
constexpr UINT32 kTitleKeyFrame = 90, kMenuKeyFrame = 150;
constexpr unsigned kAutoSym = 510;
bool     s_AutoStart = false;

// Keys let go in the frame they went down: held until kTapFrames have passed.
constexpr unsigned kTapFrames = 3;
constexpr unsigned kSyms = 512;
constexpr unsigned kAlphaLockSym = kSyms - 1;
UINT32   s_FrameCount = 0;
UINT32   s_DownAt[ kSyms ];
bool     s_Held[ kSyms ];
bool     s_Pending[ kSyms ];
bool     s_HidesShift[ kSyms ];

void Release( unsigned sym )
{
	iTMS9901 *pic = s_Machine->PIC( );
	pic->VKeyUp( int( sym ));
	if( s_HidesShift[ sym ] )
	{
		pic->UnHideShiftKey( );
		s_HidesShift[ sym ] = false;
	}
	s_Held[ sym ] = false;
	s_Pending[ sym ] = false;
}

void ReleaseDue( )
{
	for( unsigned sym = 0; sym < kSyms; sym++ )
	{
		if( s_Pending[ sym ] && s_FrameCount - s_DownAt[ sym ] >= kTapFrames )
		{
			Release( sym );
		}
	}
}

void Say( const char *what )
{
	if( s_log != nullptr )
	{
		s_log( what );
	}
}

}  // namespace

extern "C" {

int ti99_init( const uint8_t *rom, const uint8_t *grom, const uint8_t *speech, void (*log)( const char * ))
{
	s_log = log;
	hirav_compat_log = log;

	// The level 0 vector: a workspace in the scratchpad, the code in the ROM
	// (ti99sim checks the same, and only warns)
	const UINT16 wp = UINT16(( rom[ 0 ] << 8 ) | rom[ 1 ] ), pc = UINT16(( rom[ 2 ] << 8 ) | rom[ 3 ] );
	if((( wp & 0xFF00 ) != 0x8300 ) || (( pc & 0xE000 ) != 0x0000 ))
	{
		Say( "ti99: that is not a TI-99/4A console ROM (its reset vector is wrong)" );
		return 1;
	}

	s_Console = new cHiravCartridge( "TI-99/4A Console" );
	s_Console->AddCpu( 0x0000, 0, rom, 0x2000, 0x2000, BANK_ROM );
	s_Console->AddGrom( 0, grom, 3 * GROM_BANK_SIZE );
	// The 32K memory expansion: >2000->3FFF and >A000->FFFF
	s_Console->AddCpu( 0x2000, 0, nullptr, 0, 0x2000, BANK_RAM );
	s_Console->AddCpu( 0xA000, 0, nullptr, 0, 0x6000, BANK_RAM );

	hirav_speech_rom = speech;
	iTMS5220 *synthesizer = speech ? new cTMS5220 : nullptr;
	hirav_speech_rom = nullptr;

	s_Machine = new cHiravTI994A( s_Console, new cHiravTMS9918A, new cHiravTMS9919, synthesizer );
	s_Machine->AddRef( );
	return 0;
}

int ti99_insert( const uint8_t *c, uint32_t c_size, const uint8_t *d, uint32_t d_size, const uint8_t *g, uint32_t g_size )
{
	cHiravCartridge *cart = new cHiravCartridge( "cartridge" );
	if( c != nullptr && c_size > 0 )
	{
		// 8 KiB a bank at >6000; a C file over 8 KiB is its banks in order
		const uint32_t banks = ( c_size + 0x1FFF ) / 0x2000;
		for( uint32_t b = 0; b < banks && b < 256; b++ )
		{
			cart->AddCpu( 0x6000, int( b ), c + b * 0x2000, c_size - b * 0x2000, 0x2000, BANK_ROM );
		}
		if( d != nullptr && d_size > 0 && banks == 1 )
		{
			cart->AddCpu( 0x6000, 1, d, d_size, 0x2000, BANK_ROM );
		}
	}
	if( g != nullptr && g_size > 0 )
	{
		cart->AddGrom( 3, g, g_size );
	}
	if( !cart->IsValid( ))
	{
		delete cart;
		return 1;
	}
	s_Cartridge = cart;
	s_Machine->InsertCartridge( cart );
	return 0;
}

void ti99_frame( int16_t *audio, int n )
{
	if( s_AutoStart && ( s_FrameCount == kTitleKeyFrame || s_FrameCount == kMenuKeyFrame ))
	{
		const unsigned key = s_FrameCount == kTitleKeyFrame ? TI99_K_SPACE : TI99_K_2;
		ti99_keys( kAutoSym, 1, key, TI99_K_NONE, 0 );
		ti99_keys( kAutoSym, 0, 0, 0, 0 );			// a tap: held kTapFrames
		if( s_FrameCount == kMenuKeyFrame )
		{
			s_AutoStart = false;
		}
	}
	ReleaseDue( );
	s_Machine->Frame( audio, n );
	s_Machine->Picture( )->Draw( s_Bitmap );
	s_FrameCount++;
}

const uint8_t *ti99_bitmap( void )		{ return s_Bitmap; }
const uint32_t *ti99_palette( void )	{ return kPalette; }

void ti99_keys( unsigned sym, int down, unsigned k1, unsigned k2, int hide_shift )
{
	if( sym >= kAlphaLockSym )
	{
		return;
	}
	iTMS9901 *pic = s_Machine->PIC( );
	if( down )
	{
		if( s_Held[ sym ] )
		{
			Release( sym );
		}
		pic->VKeysDown( int( sym ), VIRTUAL_KEY_E( k1 ), VIRTUAL_KEY_E( k2 ));
		if( hide_shift )
		{
			pic->HideShiftKey( );
			s_HidesShift[ sym ] = true;
		}
		s_Held[ sym ] = true;
		s_DownAt[ sym ] = s_FrameCount;
		return;
	}
	if( !s_Held[ sym ] )
	{
		return;
	}
	if( s_FrameCount - s_DownAt[ sym ] < kTapFrames )
	{
		s_Pending[ sym ] = true;		// ReleaseDue lets it go
		return;
	}
	Release( sym );
}

void ti99_autostart( int on )
{
	s_AutoStart = on != 0;
}

void ti99_alpha_lock( int on )
{
	iTMS9901 *pic = s_Machine->PIC( );
	const bool now = s_Held[ kAlphaLockSym ];
	if( on && !now )
	{
		pic->VKeyDown( kAlphaLockSym, VK_CAPSLOCK );
		s_Held[ kAlphaLockSym ] = true;
	}
	else if( !on && now )
	{
		pic->VKeyUp( kAlphaLockSym );
		s_Held[ kAlphaLockSym ] = false;
	}
}

void ti99_release_keys( void )
{
	for( unsigned sym = 0; sym < kAlphaLockSym; sym++ )
	{
		if( s_Held[ sym ] )
		{
			Release( sym );
		}
	}
	for( int stick = 0; stick < 2; stick++ )
	{
		ti99_joystick( stick, 0, 0, 0 );
	}
}

void ti99_joystick( int stick, int x, int y, int fire )
{
	iTMS9901 *pic = s_Machine->PIC( );
	pic->SetJoystickX( stick & 1, x );
	pic->SetJoystickY( stick & 1, y );
	pic->SetJoystickButton( stick & 1, fire != 0 );
}

void ti99_reset( void )
{
	s_Machine->Reset( );
}

}  // extern "C"
