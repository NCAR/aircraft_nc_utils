/*
-------------------------------------------------------------------------
OBJECT NAME:	nasaLangley.c

FULL NAME:	NASA ASCII to Nimbus-netCDF Low Rate

ENTRY POINTS:	CreateNASAlangNetCDF()

DESCRIPTION:	Translate NASA ASCII file to Nimbus Low Rate netCDF file

COPYRIGHT:	University Corporation for Atmospheric Research, 1996-07
-------------------------------------------------------------------------
*/

#include "define.h"

extern struct tm	StartFlight;	// Shared with SetNASABaseTime().

/* -------------------------------------------------------------------- */
void CreateNASAlangNetCDF(FILE *fp)
{
  size_t i, j, cnt;
  int	year, month, day;
  int	ndims, dims[3], TimeDim, RateDim;
  char	*p, name[16], units[16], tmp[32];
  float	missingVal = MISSING_VALUE;


  /* Global Attributes.
   */
  strcpy(buffer, "NCAR-RAF/nimbus");
  status = nc_put_att_text(ncid, NC_GLOBAL, "Conventions", strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);

  {
  time_t	t;
  struct tm	tm;

  memset(&tm, 0, sizeof(struct tm));
  tm.tm_isdst = -1;
  t = time(0);
  tm = *gmtime(&t);
  strftime(buffer, 128, "%h %d %R GMT %Y", &tm);
  status = nc_put_att_text(ncid, NC_GLOBAL, "DateConvertedFromASCII", 
                  strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);
  }


  fgets(buffer, BUFFSIZE, fp);
  SkipNlines = atoi(buffer);
  printf("SkipNlines: %d\n", SkipNlines);

  fgets(buffer, BUFFSIZE, fp);	/* Skip file name	*/
  printf("Skip file name: %s", buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  status = nc_put_att_text(ncid, NC_GLOBAL, "PI", strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);
  printf("PI: %s\n", buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  status = nc_put_att_text(ncid, NC_GLOBAL, "Species", strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);
  printf("Species: %s\n", buffer);

  fgets(buffer, BUFFSIZE, fp);
  buffer[strlen(buffer)-1] = '\0';
  status = nc_put_att_text(ncid, NC_GLOBAL, "ProjectName", strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);
  printf("ProjectName: %s\n", buffer);

  fgets(buffer, BUFFSIZE, fp);
  printf("date span: %s\n", buffer);
  if (strchr(buffer, ','))
    sscanf(buffer, "%d , %d , %d", &year, &month, &day);
  else
    sscanf(buffer, "%d %d %d", &year, &month, &day);

  if (year > 1900) year -= 1900;
  StartFlight.tm_year = year;
  StartFlight.tm_mon = month - 1;
  StartFlight.tm_mday = day;

  snprintf(tmp, sizeof(tmp), "%02d/%02d/%d", month, day, 1900 + year);
  status = nc_put_att_text(ncid, NC_GLOBAL, "FlightDate", strlen(tmp)+1, tmp);
  if (status != NC_NOERR) handle_error(status);

  if (strchr(buffer, ','))
    sscanf(buffer, "%*d , %*d , %*d , %d , %d , %d", &year, &month, &day);
  else
    sscanf(buffer, "%*d %*d %*d %d %d %d", &year, &month, &day);

  if (year > 1900) year -= 1900;
  snprintf(buffer, BUFFSIZE, "%02d/%02d/%d", month, day, 1900 + year);
  status = nc_put_att_text(ncid, NC_GLOBAL, "DateProcessed", strlen(buffer)+1, buffer);
  if (status != NC_NOERR) handle_error(status);


  fgets(buffer, BUFFSIZE, fp);
  snprintf(tmp, sizeof(tmp), "%d", atoi(buffer));
  status = nc_put_att_text(ncid, NC_GLOBAL, "FlightNumber", strlen(tmp)+1, tmp);
  if (status != NC_NOERR) handle_error(status);
  printf("FlightNumber: %s\n", tmp);

  /* Time segments.  Will be updated later.
   */
  status = nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", DEFAULT_TI_LENGTH, buffer);
  if (status != NC_NOERR) handle_error(status);


  fgets(buffer, BUFFSIZE, fp);
  nVariables = atoi(buffer);
  printf("nVariables: %d\n", nVariables);

  fgets(buffer, BUFFSIZE, fp);	/* Skip nComment lines.	*/
  printf("Skip nComment lines: %s\n", buffer);

  /* File type, we support type = 1 */
  fgets(buffer, BUFFSIZE, fp);
  if (atoi(buffer) != 1)
    {
    fprintf(stderr, "Only support data type = 1 (line 10).\n");
    exit(1);
    }


  /* First dimension is time dimension.
   * Second is Rate in Hz.
   * Third is Vector Length.
   */
  status = nc_def_dim(ncid, "Time", NC_UNLIMITED, &TimeDim);
  if (status != NC_NOERR) handle_error(status);

  fgets(buffer, BUFFSIZE, fp);	/* Line 11, Averaging Rate	*/
  BaseDataRate = atoi(buffer);

  fgets(buffer, BUFFSIZE, fp);	/* Line 12, Data Rate (Hz)	*/
  if (atoi(buffer) >= 1)
    dataRate = atoi(buffer);
  else
    fprintf(stderr, "Invalid data rate on line 12, using %d Hz.\n", dataRate);
  snprintf(buffer, BUFFSIZE, "sps%d", dataRate);
  status = nc_def_dim(ncid, buffer, dataRate, &RateDim);
  if (status != NC_NOERR) handle_error(status);

  ndims = 1;
  dims[0] = TimeDim;
  dims[1] = RateDim;

  if (dataRate > 1)
    ndims = 2;


  /* Time Variables.
   */
  createTime(dims);

  /* For each variable:
   *	- Set dimensions
   *	- define variable
   *	- Set attributes
   */
  fgets(buffer, BUFFSIZE, fp);
  fgets(buffer, BUFFSIZE, fp);	/* Skip Julian day & seconds.	*/
  nVariables -= 2;

  for (i = 0; i < (size_t)nVariables; ++i)
  {
    fgets(buffer, BUFFSIZE, fp);

    /* name, units, scale, offset, (2 unused), missing value.  Missing
     * fields get defaults rather than crashing, and names and units are
     * cut to fit their buffers.
     */
    p = strtok(buffer, "\t ,\r\n");
    for (cnt = j = 0; p && p[j] && cnt < sizeof(name)-1; ++j)
      if (isalnum((unsigned char)p[j]))
        name[cnt++] = p[j];

    name[cnt] = '\0';
    if (cnt == 0)
      snprintf(name, sizeof(name), "VAR%zu", i+1);

    p = strtok(NULL, "\t ,\r\n");
    for (cnt = j = 0; p && p[j] && cnt < sizeof(units)-1; ++j)
      if (isalnum((unsigned char)p[j]) || p[j] == '/')
        units[cnt++] = p[j];

    units[cnt] = '\0';
    if (cnt == 0)
      snprintf(units, sizeof(units), "%s", noUnits);


    p = strtok(NULL, "\t ,\r\n");
    scale[i] = p ? atof(p) : 1.0;

    p = strtok(NULL, "\t ,\r\n");
    offset[i] = p ? atof(p) : 0.0;

    p = strtok(NULL, "\t ,\r\n");
    if (p) p = strtok(NULL, "\t ,\r\n");
    if (p) p = strtok(NULL, "\t ,\r\n");
    missingVals[i] = p ? atof(p) : MISSING_VALUE;


    if (verbose)
      printf("Adding variable [%s] with units of [%s]\n", name, units);

    status = nc_def_var(ncid, name, NC_FLOAT, ndims, dims, &varid[i]);
    if (status != NC_NOERR) handle_error(status);
    status = nc_put_att_float(ncid,varid[i], "_FillValue",NC_FLOAT, 1, &missingVal);
    if (status != NC_NOERR) handle_error(status);
    status = nc_put_att_text(ncid, varid[i], "units", strlen(units)+1, units);
    if (status != NC_NOERR) handle_error(status);
    status = nc_put_att_text(ncid, varid[i], "long_name", strlen(noTitle)+1, noTitle);
    if (status != NC_NOERR) handle_error(status);
  }
}	/* END CREATENASALANGNETCDF */

/* END NASALANGLEY.C */
