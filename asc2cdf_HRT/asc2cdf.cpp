/*
-------------------------------------------------------------------------
OBJECT NAME:	asc2cdf.cpp

FULL NAME:	ASCII to Nimbus-netCDF Low Rate

ENTRY POINTS:	main()

STATIC FNS:

DESCRIPTION:	Translate ASCII file to Nimbus Low Rate netCDF file

COPYRIGHT:	University Corporation for Atmospheric Research, 1996-7
-------------------------------------------------------------------------
*/

#define _XOPEN_SOURCE
#include "define.h"
#include <raf/constants.h>

#include <sys/types.h>
#include <sys/stat.h>

char	buffer[BUFFSIZE];

int	ncid;
int	timeVarID, varid[MAX_VARS], nVariables;
float	scale[MAX_VARS], offset[MAX_VARS], missingVals[MAX_VARS];

struct tm StartFlight;
bool	flightDateGiven = false;
char	FlightDate[50] = "";

static FILE     *inFP;
static size_t   nRecords;

/* Command line option flags.
 */
InputFileType	fileType = PLAIN_FILE;
bool	sexSinceMidnight = false;
int	SkipNlines = 1;

int		BaseDataRate = 1, dataRate = 10;

const char	*noTitle = "No Title";
const char	*noUnits = "Unk";


static int ProcessArgv(int argc, char **argv);
//static void WriteMissingData(int, int);


/* -------------------------------------------------------------------- */
int main(int argc, char *argv[])
{
  int	i, hz, hour, minute, second, currSecond, firstSecond = 0, timeValue;
  int	startHour, startMinute, startSecond, shortRows = 0;
  bool	rowShort;
  char	*p;
  float	dataValue;
  size_t	index[2];

  i = ProcessArgv(argc, argv);

  if ((argc - i) < 2)
    {
    fprintf(stderr, "Usage: asc2cdfH [-d yyyy-mm-dd] [-b time_t] [-a | -i | -l] [-m] [-r n] [-s n] ascii_file output.nc\n");
    exit(1);
    }

  const char *outFile = argv[i+1];

  if ((inFP = fopen(argv[i], "r")) == NULL)
    {
    fprintf(stderr, "Can't open %s.\n", argv[i]);
    exit(1);
    }


  if (nc_create(outFile, NC_CLOBBER, &ncid) != NC_NOERR)
    {
    fprintf(stderr, "Can't destroy %s.\n", outFile);
    exit(1);
    }


  switch (fileType)
    {
    case PLAIN_FILE:
      CreatePlainNetCDF(inFP);
      break;

    case NASA_AMES:
      CreateNASAamesNetCDF(inFP);
      break;

    case NASA_LANGLEY:
      CreateNASAlangNetCDF(inFP);
      break;

    case ICARTT:
      CreateICARTTnetCDF(inFP);
      break;
    }


  if (BaseDataRate < 1)
    BaseDataRate = 1;

  printf("Averaging Period = %d, Data Rate = %dHz\n", BaseDataRate, dataRate);

  if (fileType == ICARTT)
    {
    ReadICARTTData(inFP);
    nc_close(ncid);
    chmod(outFile, 0666);
    fclose(inFP);
    return(0);
    }

  /* Start uploading data.
   */
  rewind(inFP);

  while (SkipNlines--)
    fgets(buffer, BUFFSIZE, inFP);


  for (nRecords = 0; fgets(buffer, BUFFSIZE, inFP); )
    {
    if (strlen(buffer) < 2)
      continue;

    p = strtok(buffer, ", \t\r\n");

    if (fileType == NASA_LANGLEY && p)	/* Skip Julian day	*/
      p = strtok(NULL, ", \t\r\n");

    if (p == NULL)	/* Blank line, or no time column.	*/
      continue;


    if (sexSinceMidnight)
      {
//      currSecond = atof(p);

      if (nRecords == 0)	// Roll our own time, for non-uniform time.
        currSecond = atoi(p);
      else
        ++currSecond;

//if (atoi(p) == 70200) printf("19:30 = %d\n", currSecond);
//if (atoi(p) == 73800) printf("20:30 = %d\n", currSecond);

      hour = currSecond / 3600; currSecond -= hour * 3600;
      minute = currSecond / 60; currSecond -= minute * 60;
      second = currSecond;
      }
    else
      {
      hour = atoi(p);
      minute = atoi(&p[3]);
      second = atoi(&p[6]);
      }

    if (hour > 23)
      hour -= 24;

    currSecond = hour * 3600 + minute * 60 + second;

    if (nRecords == 0)
      {
      startHour = hour;
      startMinute = minute;
      startSecond = second;
      firstSecond = currSecond;
      }

    /* Time is seconds since midnight from this row's own time stamp.
     * Past midnight it keeps counting beyond 86400, as asc2cdf does.
     */
    timeValue = currSecond;
    if (timeValue < firstSecond)
      timeValue += 86400;
    nc_put_var1_int(ncid, timeVarID, &nRecords, &timeValue);

    for (hz = 0; hz < dataRate; ++hz)
      {
      rowShort = false;

      for (i = 0; i < nVariables; ++i)
        {
        /* A row with fewer values than variables gets MISSING_VALUE for
         * the rest, as in asc2cdf.
         */
        if ((p = strtok(NULL, ", \t\r\n")) == NULL)
          {
          rowShort = true;
          dataValue = MISSING_VALUE;
          }
        else
          {
          dataValue = atof(p);

          if (fileType != PLAIN_FILE)
            {
            if (dataValue == missingVals[i])
              dataValue = MISSING_VALUE;
            else
              dataValue = dataValue * scale[i] + offset[i];
            }
          }

        index[0] = nRecords; index[1] = hz;
        nc_put_var1_float(ncid, varid[i], index, &dataValue);
        }

      if (rowShort)
        ++shortRows;

      if (hz != dataRate-1)
        if (fgets(buffer, BUFFSIZE, inFP) == NULL)
          break;

      p = strtok(buffer, ", \t\r\n");

      if (fileType == NASA_LANGLEY && p)	/* Skip Julian day	*/
        p = strtok(NULL, ", \t\r\n");
      }

    ++nRecords;
    }

  if (shortRows)
    fprintf(stderr, "%d rows had fewer than %d data values; the rest were set to missing.\n",
	shortRows, nVariables);


  snprintf(buffer, BUFFSIZE, "%02d:%02d:%02d-%02d:%02d:%02d",
          startHour, startMinute, startSecond, hour, minute, second);
printf("TimeInterval = %s\n", buffer);
  nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", strlen(buffer)+1, buffer);

  nc_close(ncid);
  chmod(outFile, 0666);

  fclose(inFP);

  return(0);

}	/* END MAIN */

/* -------------------------------------------------------------------- */
/* Define the Time variable, matching asc2cdf's createTime().  Its units
 * come from StartFlight, which each reader sets before calling this.
 */
void createTime(int dims[])
{
  int	missing_val = (int)MISSING_VALUE;
  const char	*p;

  nc_def_var(ncid, "Time", NC_INT, 1, dims, &timeVarID);
  nc_put_att_int(ncid, timeVarID, "_FillValue", NC_INT, 1, &missing_val);
  setTimeUnits();
  p = "time";
  nc_put_att_text(ncid, timeVarID, "standard_name", strlen(p)+1, p);
  p = "time of measurement";
  nc_put_att_text(ncid, timeVarID, "long_name", strlen(p)+1, p);
  p = TIME_UNITS_FORMAT;
  nc_put_att_text(ncid, timeVarID, "strptime_format", strlen(p)+1, p);
}

/* -------------------------------------------------------------------- */
/* ISO 8601 UTC, e.g. "seconds since 2026-05-04T00:00:00Z".
 */
void setTimeUnits()
{
  strftime(buffer, BUFFSIZE, TIME_UNITS_FORMAT, &StartFlight);
  nc_put_att_text(ncid, timeVarID, "units", strlen(buffer)+1, buffer);
}

/* -------------------------------------------------------------------- */
/*
static void WriteMissingData(int currSecond, int lastSecond)
{
  int	i, j, ts;
  int	hour, minute, second;
  float	dataValue;

  ts = (lastSecond += BaseDataRate);

  hour = ts / 3600; ts -= hour * 3600;
  minute = ts / 60; ts -= minute * 60;
  second = ts;

  for (i = lastSecond; i < currSecond; i += BaseDataRate, ++nRecords)
    {
    dataValue = (float)(nRecords * BaseDataRate);
    nc_put_var1_float(ncid, timeOffsetID, &nRecords, &dataValue);
    dataValue = (float)hour;
    nc_put_var1_float(ncid, varid[0], &nRecords, &dataValue);
    dataValue = (float)minute;
    nc_put_var1_float(ncid, varid[1], &nRecords, &dataValue);
    dataValue = (float)second;
    nc_put_var1_float(ncid, varid[2], &nRecords, &dataValue);

    dataValue = MISSING_VALUE;

    for (j = 0; j < nVariables; ++j)
      nc_put_var1_float(ncid, varid[j+3], &nRecords, &dataValue);

    if ((second += BaseDataRate) > 59)
      {
      second = 0;
      if (++minute > 59)
        {
        minute = 0;
        if (++hour > 23)
          hour = 0;
        }
      }
    }

}*/	/* END WRITEMISSINGDATA */

/* -------------------------------------------------------------------- */
static int ProcessArgv(int argc, char **argv)
{
  int	i;

  for (i = 1; i < argc; ++i)
    {
    if (argv[i][0] != '-')
      break;

    switch (argv[i][1])
      {
      /* -d and -b give the flight date for plain files, as in asc2cdf.
       * Time is anchored at midnight UTC, so only the date is used.
       */
      case 'd':
        {
        struct tm tm;
        memset(&tm, 0, sizeof(tm));
        if (strptime(argv[++i], "%F", &tm) == NULL)
          {
          fprintf(stderr, "Invalid -d date %s, expected yyyy-mm-dd.\n", argv[i]);
          exit(1);
          }
        memset(&StartFlight, 0, sizeof(StartFlight));
        StartFlight.tm_year = tm.tm_year;
        StartFlight.tm_mon = tm.tm_mon;
        StartFlight.tm_mday = tm.tm_mday;
        snprintf(FlightDate, sizeof(FlightDate), "%02d/%02d/%4d",
                 tm.tm_mon+1, tm.tm_mday, tm.tm_year+1900);
        flightDateGiven = true;
        }
        break;

      case 'b':
        {
        char *end;
        time_t t = (time_t)strtol(argv[++i], &end, 10);
        if (*argv[i] == '\0' || *end != '\0')
          {
          fprintf(stderr, "Invalid -b time %s, expected Unix seconds.\n", argv[i]);
          exit(1);
          }
        if (strlen(FlightDate) > 0)
          {
          fprintf(stderr, "-d option trumps -b option, BaseTime ignored.\n");
          break;
          }
        struct tm tm;
        gmtime_r(&t, &tm);
        memset(&StartFlight, 0, sizeof(StartFlight));
        StartFlight.tm_year = tm.tm_year;
        StartFlight.tm_mon = tm.tm_mon;
        StartFlight.tm_mday = tm.tm_mday;
        flightDateGiven = true;
        }
        break;

      case 'm':
        sexSinceMidnight = true;
        break;

      case 'a':
        fileType = NASA_AMES;
        sexSinceMidnight = true;
        break;

      case 'l':
        fileType = NASA_LANGLEY;
        sexSinceMidnight = true;
        break;

      case 'i':
        fileType = ICARTT;
        sexSinceMidnight = true;
        break;

      case 'r':
        {
        float rate = atof(argv[++i]);
        if (rate < 1.0)
          {
          fprintf(stderr, "Invalid rate %s, must be 1 Hz or greater.\n", argv[i]);
          exit(1);
          }
        dataRate = (int)(rate + 0.5);
        }
        break;

      case 's':
        SkipNlines = atoi(argv[++i]);
        break;

      default:
        fprintf(stderr, "Invalid option %s, ignoring.\n", argv[i]);
      }

    }

  return(i);

}	/* END PROCESSARGV */

/* END ASC2CDF.C */
