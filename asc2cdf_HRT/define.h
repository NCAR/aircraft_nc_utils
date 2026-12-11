#define NO_NETCDF_2

#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>

#include <netcdf.h>

#define BUFFSIZE            8192
#define MAX_VARS            500
#define DEFAULT_TI_LENGTH   (20)
#define MISSING_VALUE       (-32767.0)

/* High-rate samples go in the slot floor(time * rate + SUBSEC_TOLERANCE).
 * The tolerance, a fraction of one sample interval, keeps times that were
 * rounded when written (e.g. 61289.1111 at 18 Hz) from falling one slot
 * early.  Same value as asc2cdf.
 */
#define SUBSEC_TOLERANCE    (0.05)
#define TIME_UNITS_FORMAT   "seconds since %Y-%m-%dT%H:%M:%SZ"

enum InputFileType { PLAIN_FILE, NASA_AMES, NASA_LANGLEY, ICARTT };

extern char	buffer[];
extern int	ncid, varid[], nVariables, timeVarID;
extern float	scale[], offset[], missingVals[];
extern const char	*noTitle, *noUnits;
extern int	BaseDataRate, dataRate;
extern struct tm	StartFlight;	// Time units: flight date, 00:00:00 UTC
extern bool	flightDateGiven;	// -d or -b gave the flight date
extern char	FlightDate[];		// -d date as mm/dd/yyyy, else ""

extern int	SkipNlines;

void CreateNASAamesNetCDF(FILE *fp);
void CreateNASAlangNetCDF(FILE *fp);
void CreatePlainNetCDF(FILE *fp);
void CreateICARTTnetCDF(FILE *fp);
void ReadICARTTData(FILE *fp);
void createTime(int dims[]);
void setTimeUnits(void);
