/*
-------------------------------------------------------------------------
OBJECT NAME:	ICARTT.cpp

FULL NAME:	ICARTT ASCII to Nimbus-netCDF High Rate

ENTRY POINTS:	CreateICARTTnetCDF()
		ReadICARTTData()

STATIC FNS:	readHeaderLine(), splitCSV(), trim()

DESCRIPTION:	Translate an ICARTT (FFI 1001) file to a Nimbus High Rate
		netCDF file.

		Header layout (ICARTT 1001):
		  NLHEAD, FFI
		  PI name
		  Organization
		  Data source description
		  Mission name
		  IVOL, NVOL
		  Start date (yyyy, mm, dd), Revision date (yyyy, mm, dd)
		  Data interval
		  Independent variable (e.g. Start_UTC, seconds)
		  NV
		  Scale factors (comma separated)
		  Missing values (comma separated)
		  NV lines of: name, units[, standard_name[, long_name]]
		  NSCOML, followed by NSCOML special comment lines
		  NNCOML, followed by NNCOML normal comment lines,
		    the last of which is the column header line.

		The independent variable is seconds since midnight UTC of
		the start date, may contain fractional seconds, and may
		exceed 86400 for flights crossing midnight.  Each sample is
		placed into the [second, sample] slot given by its own
		timestamp, so data may start mid-second and may have gaps.

REFERENCED BY:	main()

COPYRIGHT:	University Corporation for Atmospheric Research, 2026
-------------------------------------------------------------------------
*/

#include "define.h"

#include <cmath>
#include <string>
#include <vector>

static long	firstSecond = 0;	// Start_UTC (whole seconds) of first record

/* -------------------------------------------------------------------- */
static std::string trim(const std::string &s)
{
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos)
    return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

/* -------------------------------------------------------------------- */
static std::vector<std::string> splitCSV(const char *line)
{
  std::vector<std::string> fields;
  std::string s(line);
  size_t start = 0, comma;

  do
    {
    comma = s.find(',', start);
    fields.push_back(trim(s.substr(start, comma == std::string::npos ?
				std::string::npos : comma - start)));
    start = comma + 1;
    }
  while (comma != std::string::npos);

  return fields;
}

/* -------------------------------------------------------------------- */
static std::string readHeaderLine(FILE *fp, const char *what)
{
  if (fgets(buffer, BUFFSIZE, fp) == NULL)
    {
    fprintf(stderr, "ICARTT: unexpected end of file reading %s.\n", what);
    exit(1);
    }

  return trim(buffer);
}

/* -------------------------------------------------------------------- */
static void putGlobal(const char *name, const std::string &value)
{
  nc_put_att_text(ncid, NC_GLOBAL, name, value.length()+1, value.c_str());
}

/* -------------------------------------------------------------------- */
void CreateICARTTnetCDF(FILE *fp)
{
  int	i, FFI = 0, dims[2], TimeDim, RateDim;
  int	year, month, day, pyear, pmonth, pday;
  float	missing_val = MISSING_VALUE;
  char	tmp[32];
  std::string	line;
  std::vector<std::string>	names, units, stdNames, titles, fields;


  /* Dimensions.
   */
  nc_def_dim(ncid, "Time", NC_UNLIMITED, &TimeDim);

  snprintf(buffer, BUFFSIZE, "sps%d", dataRate);
  nc_def_dim(ncid, buffer, dataRate, &RateDim);


  /* Global Attributes.
   */
  putGlobal("Conventions", "NCAR-RAF/nimbus");

  {
  time_t	t = time(0);
  struct tm	tm = *gmtime(&t);

  strftime(buffer, 128, "%F %T %z", &tm);
  putGlobal("DateConvertedFromASCII", buffer);
  }


  /* NLHEAD, FFI
   */
  line = readHeaderLine(fp, "NLHEAD, FFI");
  if (sscanf(line.c_str(), "%d , %d", &SkipNlines, &FFI) != 2 &&
      sscanf(line.c_str(), "%d %d", &SkipNlines, &FFI) != 2)
    {
    fprintf(stderr, "ICARTT: can't parse NLHEAD, FFI from first line [%s].\n",
	line.c_str());
    exit(1);
    }

  if (FFI != 1001)
    {
    fprintf(stderr, "ICARTT: only FFI 1001 is supported, file is FFI %d.\n", FFI);
    exit(1);
    }

  putGlobal("PI", readHeaderLine(fp, "PI"));
  putGlobal("Source", readHeaderLine(fp, "organization"));
  putGlobal("SNAME", readHeaderLine(fp, "data source description"));
  putGlobal("ProjectName", readHeaderLine(fp, "mission name"));

  /* Skip IVOL, NVOL */
  readHeaderLine(fp, "IVOL, NVOL");


  /* Start date and revision date.
   */
  line = readHeaderLine(fp, "dates");
  if (sscanf(line.c_str(), "%d , %d , %d , %d , %d , %d",
	&year, &month, &day, &pyear, &pmonth, &pday) != 6 &&
      sscanf(line.c_str(), "%d %d %d %d %d %d",
	&year, &month, &day, &pyear, &pmonth, &pday) != 6)
    {
    fprintf(stderr, "ICARTT: can't parse dates from [%s].\n", line.c_str());
    exit(1);
    }

  memset(&StartFlight, 0, sizeof(StartFlight));
  StartFlight.tm_year = year - 1900;
  StartFlight.tm_mon = month - 1;
  StartFlight.tm_mday = day;

  snprintf(tmp, sizeof(tmp), "%02d/%02d/%04d", month, day, year);
  putGlobal("FlightDate", tmp);

  snprintf(tmp, sizeof(tmp), "%02d/%02d/%04d", pmonth, pday, pyear);
  putGlobal("DateProcessed", tmp);


  /* Data interval.  Samples are placed by timestamp, so this is
   * informational only.
   */
  line = readHeaderLine(fp, "data interval");
  printf("ICARTT data interval: %s, writing at %d Hz\n", line.c_str(), dataRate);


  /* Time segments.  Will be updated later.
   */
  {
  char ti[DEFAULT_TI_LENGTH];
  memset(ti, ' ', sizeof(ti));
  nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", sizeof(ti), ti);
  }


  /* Skip independent variable (Start_UTC, seconds) */
  readHeaderLine(fp, "independent variable");


  /* Primary variables.
   */
  nVariables = atoi(readHeaderLine(fp, "number of variables").c_str());
  if (nVariables < 1 || nVariables + 3 > MAX_VARS)
    {
    fprintf(stderr, "ICARTT: invalid number of variables %d.\n", nVariables);
    exit(1);
    }

  fields = splitCSV(readHeaderLine(fp, "scale factors").c_str());
  for (i = 0; i < nVariables; ++i)
    {
    scale[i] = i < (int)fields.size() ? atof(fields[i].c_str()) : 1.0;
    offset[i] = 0.0;
    }

  fields = splitCSV(readHeaderLine(fp, "missing values").c_str());
  for (i = 0; i < nVariables; ++i)
    missingVals[i] = i < (int)fields.size() ? atof(fields[i].c_str()) : -99999.0;

  /* name, units[, standard_name[, long_name]] */
  for (i = 0; i < nVariables; ++i)
    {
    fields = splitCSV(readHeaderLine(fp, "variable description").c_str());
    names.push_back(fields[0]);
    units.push_back(fields.size() > 1 && fields[1].length() ? fields[1] : noUnits);

    if (fields.size() > 3)
      {
      stdNames.push_back(fields[2]);
      titles.push_back(fields[3]);
      }
    else
      {
      stdNames.push_back("");
      titles.push_back(fields.size() > 2 ? fields[2] : names[i]);
      }
    }


  /* The last header line holds the column names; prefer those for the
   * netCDF variable names (e.g. O3_HR_ppbv rather than O3).
   */
  rewind(fp);
  for (i = 0; i < SkipNlines; ++i)
    readHeaderLine(fp, "header");

  fields = splitCSV(buffer);
  if ((int)fields.size() == nVariables + 1)
    for (i = 0; i < nVariables; ++i)
      names[i] = fields[i+1];
  else
    fprintf(stderr,
	"ICARTT: column header has %zu names, expected %d; using names from variable descriptions.\n",
	fields.size(), nVariables + 1);


  /* Find the first data time, so Time/base_time start there.
   */
  while (fgets(buffer, BUFFSIZE, fp) && trim(buffer).empty())
    ;

  firstSecond = (long)floor(atof(buffer));

  StartFlight.tm_hour = StartFlight.tm_min = 0;
  StartFlight.tm_sec = (int)firstSecond;
  BaseTime = timegm(&StartFlight);	// Also normalizes StartFlight.


  /* Time variables.
   */
  dims[0] = TimeDim;
  dims[1] = RateDim;

  AddTimeVariables(dims);

  for (i = 0; i < 3; ++i)
    {
    const char *p = time_vars[i];
    nc_def_var(ncid, p, NC_FLOAT, 1, dims, &varid[i]);
    nc_put_att_text(ncid, varid[i], "units", strlen(p)+1, p);
    nc_put_att_text(ncid, varid[i], "long_name", strlen(p)+1, p);
    nc_put_att_int(ncid, varid[i], "OutputRate", NC_INT, 1, &rateOne);
    nc_put_att_float(ncid, varid[i], "_FillValue", NC_FLOAT, 1, &missing_val);
    }


  /* Data variables, [Time][spsNN].  Slots without data are left as
   * _FillValue.
   */
  for (i = 0; i < nVariables; ++i)
    {
    int status = nc_def_var(ncid, names[i].c_str(), NC_FLOAT, 2, dims, &varid[i+3]);
    if (status != NC_NOERR)
      {
      fprintf(stderr, "ICARTT: can't create variable [%s]: %s\n",
	names[i].c_str(), nc_strerror(status));
      exit(1);
      }

    printf("Adding variable [%s] with units of [%s]\n", names[i].c_str(), units[i].c_str());

    nc_put_att_float(ncid, varid[i+3], "_FillValue", NC_FLOAT, 1, &missing_val);
    nc_put_att_text(ncid, varid[i+3], "units", units[i].length()+1, units[i].c_str());
    nc_put_att_text(ncid, varid[i+3], "long_name", titles[i].length()+1, titles[i].c_str());
    if (stdNames[i].length())
      nc_put_att_text(ncid, varid[i+3], "standard_name",
		stdNames[i].length()+1, stdNames[i].c_str());
    nc_put_att_int(ncid, varid[i+3], "OutputRate", NC_INT, 1, &dataRate);
    }

  nc_enddef(ncid);

  int bt = (int)BaseTime;
  nc_put_var_int(ncid, baseTimeID, &bt);

}	/* END CREATEICARTTNETCDF */

/* -------------------------------------------------------------------- */
static void writeTimeRecord(size_t rec)
{
  long	sec = firstSecond + rec;
  float	value;

  value = (float)rec;
  nc_put_var1_float(ncid, timeVarID, &rec, &value);
  nc_put_var1_float(ncid, timeOffsetID, &rec, &value);
  value = (float)((sec / 3600) % 24);
  nc_put_var1_float(ncid, varid[0], &rec, &value);
  value = (float)((sec / 60) % 60);
  nc_put_var1_float(ncid, varid[1], &rec, &value);
  value = (float)(sec % 60);
  nc_put_var1_float(ncid, varid[2], &rec, &value);
}

/* -------------------------------------------------------------------- */
void ReadICARTTData(FILE *fp)
{
  long	lastRec = -1;
  size_t	index[2];
  int	i, shortRows = 0, backwards = 0;
  char	*p;
  float	dataValue;

  rewind(fp);
  for (i = 0; i < SkipNlines; ++i)
    fgets(buffer, BUFFSIZE, fp);

  while (fgets(buffer, BUFFSIZE, fp))
    {
    if ((p = strtok(buffer, ", \t\r\n")) == NULL)
      continue;

    /* Slot number at dataRate; the small epsilon guards against values
     * such as x.3 being stored as x.2999999.
     */
    long slot = (long)floor(atof(p) * dataRate + 1.0e-4);
    long rec = slot / dataRate - firstSecond;
    int  hz = (int)(slot % dataRate);

    if (rec < 0 || rec < lastRec)
      {
      ++backwards;
      continue;
      }

    for (; lastRec < rec; )
      writeTimeRecord(++lastRec);

    index[0] = rec; index[1] = hz;

    for (i = 0; i < nVariables; ++i)
      {
      if ((p = strtok(NULL, ", \t\r\n")) == NULL)
        {
        ++shortRows;
        break;
        }

      dataValue = atof(p);
      if (dataValue == missingVals[i])
        dataValue = MISSING_VALUE;
      else
        dataValue = dataValue * scale[i] + offset[i];

      nc_put_var1_float(ncid, varid[i+3], index, &dataValue);
      }
    }

  if (backwards)
    fprintf(stderr, "ICARTT: skipped %d rows whose time went backwards.\n", backwards);
  if (shortRows)
    fprintf(stderr, "ICARTT: %d rows had fewer than %d data values.\n", shortRows, nVariables);

  if (lastRec < 0)
    {
    fprintf(stderr, "ICARTT: no data records found.\n");
    return;
    }

  long endSec = firstSecond + lastRec;
  snprintf(buffer, BUFFSIZE, "%02ld:%02ld:%02ld-%02ld:%02ld:%02ld",
	(firstSecond / 3600) % 24, (firstSecond / 60) % 60, firstSecond % 60,
	(endSec / 3600) % 24, (endSec / 60) % 60, endSec % 60);
  printf("TimeInterval = %s\n", buffer);
  nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", strlen(buffer)+1, buffer);

}	/* END READICARTTDATA */

/* END ICARTT.CPP */
