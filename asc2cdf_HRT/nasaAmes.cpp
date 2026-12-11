/*
-------------------------------------------------------------------------
OBJECT NAME:	nasaAmes.c

FULL NAME:	NASA Ames ASCII to Nimbus-netCDF Low Rate

ENTRY POINTS:	SetNASABaseTime()
		CreateNASAamesNetCDF()

STATIC FNS:	none

DESCRIPTION:	Translate NASA ASCII file to Nimbus Low Rate netCDF file

REFERENCES:	none

REFERENCED BY:	main()

COPYRIGHT:	University Corporation for Atmospheric Research, 1996-7
-------------------------------------------------------------------------
*/

#include "define.h"
#include <raf/constants.h>

extern "C" {
char *GetMemory(size_t nbytes);
};

/* -------------------------------------------------------------------- */
/* Write base_time for the Ames, Langley and ICARTT readers.  Each sets
 * StartFlight to the flight date plus the first data second (UTC), which
 * is also what the Time units use, so base_time and Time agree.
 */
void SetNASABaseTime()
{
  BaseTime = timegm(&StartFlight);

  int bt = (int)BaseTime;
  nc_put_var_int(ncid, baseTimeID, &bt);

}	/* END SETNASABASETIME */

/* -------------------------------------------------------------------- */
void CreateNASAamesNetCDF(FILE *fp)
{
  int	i, start;
  int	FFI, year, month, day;
  int	ndims, dims[3], TimeDim, RateDim;
  const char	*p;
  char	*p1, *titles[MAX_VARS], *units[MAX_VARS], tmp[32];
  float	missing_val = MISSING_VALUE;


  /* Dimensions.
   */
  nc_def_dim(ncid, "Time", NC_UNLIMITED, &TimeDim);

  snprintf(buffer, BUFFSIZE, "sps%d", dataRate);
  nc_def_dim(ncid, buffer, dataRate, &RateDim);


  /* Global Attributes.
   */
  strcpy(buffer, "NCAR-RAF/nimbus");
  nc_put_att_text(ncid, NC_GLOBAL, "Conventions", strlen(buffer)+1, buffer);

  {
  time_t	t;
  struct tm	tm;

  t = time(0);
  tm = *gmtime(&t);
  strftime(buffer, 128, "%F %T %z", &tm);
  nc_put_att_text(ncid, NC_GLOBAL, "DateConvertedFromASCII", 
                  strlen(buffer)+1, buffer);
  }


  fgets(buffer, BUFFSIZE, fp);
  sscanf(buffer, "%d %d", &SkipNlines, &FFI);

  if (FFI < 1000 || FFI > 1999)
    {
    fprintf(stderr, "Can't handle more than one independant variable.\n");
    exit(1);
    }

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  nc_put_att_text(ncid, NC_GLOBAL, "PI", strlen(buffer)+1, buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  nc_put_att_text(ncid, NC_GLOBAL, "Source", strlen(buffer)+1, buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  nc_put_att_text(ncid, NC_GLOBAL, "SNAME", strlen(buffer)+1, buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  nc_put_att_text(ncid, NC_GLOBAL, "ProjectName", strlen(buffer)+1, buffer);


  /* Skip IVOL NVOL */
  fgets(buffer, BUFFSIZE, fp);

  fgets(buffer, BUFFSIZE, fp);
  sscanf(buffer, "%d %d %d", &year, &month, &day);
  memset(&StartFlight, 0, sizeof(StartFlight));
  StartFlight.tm_year = year - 1900;
  StartFlight.tm_mon = month - 1;
  StartFlight.tm_mday = day;

  snprintf(tmp, sizeof(tmp), "%02d/%02d/%d", month, day, year);
  nc_put_att_text(ncid, NC_GLOBAL, "FlightDate", strlen(tmp)+1, tmp);

  sscanf(buffer, "%*d %*d %*d %d %d %d", &year, &month, &day);
  snprintf(tmp, sizeof(tmp), "%02d/%02d/%d", month, day, year);
  nc_put_att_text(ncid, NC_GLOBAL, "DateProcessed", strlen(tmp)+1, tmp);


  /* Time is written as seconds from the first data record, so start
   * base_time and the Time units there.  Peek at the first data line.
   */
  {
  long pos = ftell(fp);

  rewind(fp);
  for (i = 0; i < SkipNlines; ++i)
    fgets(buffer, BUFFSIZE, fp);

  while (fgets(buffer, BUFFSIZE, fp) && strspn(buffer, " \t\r\n") == strlen(buffer))
    ;

  StartFlight.tm_sec = atoi(buffer);
  BaseTime = timegm(&StartFlight);	// Also normalizes StartFlight.

  fseek(fp, pos, SEEK_SET);
  }


  fgets(buffer, BUFFSIZE, fp);
  if (atof(buffer) != 1.0)
    fprintf(stderr, "Non-uniform time interval, results may be sketchy.\n");


  /* Time segments.  Will be updated later.
   */
  nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", DEFAULT_TI_LENGTH, buffer);


  /* First dimension is time dimension.
   * Second is Rate in Hz.
   * Third is Vector Length.
   */
  ndims = 1;
  dims[0] = TimeDim;

  AddTimeVariables(dims);

  /* Create Time variables.
   */
  for (i = 0; i < 3; ++i)
    {
    p = time_vars[i];
    nc_def_var(ncid, time_vars[i], NC_FLOAT, 1, dims, &varid[i]);

    nc_put_att_text(ncid, varid[i], "units", strlen(p)+1, p);
    nc_put_att_text(ncid, varid[i], "long_name", strlen(p)+1, p);
    nc_put_att_int(ncid, varid[i], "OutputRate", NC_INT, 1, &rateOne);
    nc_put_att_float(ncid, varid[i], "MissingValue", NC_FLOAT, 1, &missing_val);
    }


  /* Skip XNAME */
  fgets(buffer, BUFFSIZE, fp);


  /* For each variable:
   *	- Set dimensions
   *	- define variable
   *	- Set attributes
   */
  /* Scan in Primary variables first.
   */
  fgets(buffer, BUFFSIZE, fp);
  nVariables = atoi(buffer);

  /* Get Scale Factors. */
  fgets(buffer, BUFFSIZE, fp);
  p = strtok(buffer, " \t\n");
  for (i = 0; i < nVariables; ++i)
    {
    scale[i] = atof(p);
    offset[i] = 0.0;
    p = strtok(NULL, " \t\n");
    }

  /* Get missing values, these will be translated to nimbus MISSING_VALUES.
   */
  fgets(buffer, BUFFSIZE, fp);
  p = strtok(buffer, " \t\n");
  for (i = 0; i < nVariables; ++i)
    {
    missingVals[i] = atof(p);
    p = strtok(NULL, " \t\n");
    }

  /* Get Titles. */
  for (i = 0; i < nVariables; ++i)
    {
    fgets(buffer, BUFFSIZE, fp);
    buffer[strlen(buffer)-1] = '\0';
    titles[i] = GetMemory(strlen(buffer)+1);
    strcpy(titles[i], buffer);

    if ( (p = strrchr(buffer, '(')) && (p1 = strrchr(buffer, ')')) && p1 > p)
      {
      units[i] = GetMemory(p1 - p + 1);
      *p1 = '\0';
      strcpy(units[i], p+1);
      }
    else
      {
      units[i] = GetMemory(10);
      strcpy(units[i], "Unk");
      }
    }


  /* Scan in Auxilary variables.
   */
  if (FFI == 1010)
    {
    fgets(buffer, BUFFSIZE, fp);
    start = nVariables;
    nVariables += atoi(buffer);

    /* Get Scale Factors. */
    fgets(buffer, BUFFSIZE, fp);
    p = strtok(buffer, " \t\n");
    for (i = start; i < nVariables; ++i)
      {
      scale[i] = atof(p);
      offset[i] = 0.0;
      p = strtok(NULL, " \t\n");
      }

    /* Get missing values, these will be xlated to nimbus MISSING_VALUES.
     */
    fgets(buffer, BUFFSIZE, fp);
    p = strtok(buffer, " \t\n");
    for (i = start; i < nVariables; ++i)
      {
      missingVals[i] = atof(p);
      p = strtok(NULL, " \t\n");
      }

    /* Get Titles. */
    for (i = start; i < nVariables; ++i)
      {
      fgets(buffer, BUFFSIZE, fp);
      buffer[strlen(buffer)-1] = '\0';
      titles[i] = GetMemory(strlen(buffer)+1);
      strcpy(titles[i], buffer);

      if ( (p = strrchr(buffer, '(')) && (p1 = strrchr(buffer, ')')) && p1 > p)
        {
        units[i] = GetMemory(p1 - p + 1);
        *p1 = '\0';
        strcpy(units[i], p+1);
        }
      else
        {
        units[i] = GetMemory(10);
        strcpy(units[i], "Unk");
        }
      }
    }


  /* Strip the trailing "(units)" from each title; what is left is the
   * long_name.
   */
  for (i = 0; i < nVariables; ++i)
    {
    if ( (p1 = strrchr(titles[i], '(')) && strchr(p1, ')') )
      *p1 = '\0';
    for (p1 = titles[i] + strlen(titles[i]);
         p1 > titles[i] && isspace((unsigned char)p1[-1]); )
      *--p1 = '\0';
    }


  /* Variable names come from the column header (last header line) when
   * it has one name per column, e.g. "Time LWC3 PSA SYNCH".  Otherwise
   * fall back to the title, with characters netCDF won't accept in a
   * name replaced.
   */
  char *names[MAX_VARS];
  int nNames = 0;

  rewind(fp);
  for (i = 0; i < SkipNlines; ++i)
    fgets(buffer, BUFFSIZE, fp);

  for (p1 = strtok(buffer, " ,\t\r\n"); p1; p1 = strtok(NULL, " ,\t\r\n"))
    if (nNames < MAX_VARS)
      names[nNames++] = p1;

  bool useColumnNames = (nNames == nVariables + 1);
  if (!useColumnNames)
    fprintf(stderr, "Column header has %d names, expected %d; using titles for variable names.\n",
	nNames, nVariables + 1);


  /* Data variables are [Time][spsNN].
   */
  ndims = 2;
  dims[1] = RateDim;

  for (i = 0; i < nVariables; ++i)
    {
    char name[256];

    if (useColumnNames)
      snprintf(name, sizeof(name), "%s", names[i+1]);
    else
      {
      snprintf(name, sizeof(name), "%s", titles[i]);
      for (p1 = name; *p1; ++p1)
        if (*p1 == '/')
          *p1 = '_';
      }

    if (name[0] == '\0')
      snprintf(name, sizeof(name), "VAR%d", i+1);

    if (nc_def_var(ncid, name, NC_FLOAT, ndims, dims, &varid[i+3]) != NC_NOERR)
      {
      fprintf(stderr, "Can't create variable [%s].\n", name);
      exit(1);
      }
    printf("Adding variable [%s] with units of [%s]\n", name, units[i]);
    p = units[i];
    nc_put_att_text(ncid, varid[i+3], "units", strlen(p)+1, p);
    p = titles[i];
    nc_put_att_text(ncid, varid[i+3], "long_name", strlen(p)+1, p);
    nc_put_att_int(ncid, varid[i+3], "OutputRate", NC_INT, 1, &dataRate);
    nc_put_att_float(ncid,varid[i+3], "MissingValue",NC_FLOAT, 1, &missing_val);

    free(units[i]);
    free(titles[i]);
    }

  nc_enddef(ncid);

}	/* END CREATENASAAMESNETCDF */

/* END NASAAMES.C */
