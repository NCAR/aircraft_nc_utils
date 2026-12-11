/*
-------------------------------------------------------------------------
OBJECT NAME:	plain.c

FULL NAME:	Plain ASCII files.

ENTRY POINTS:	CreatePlainNetCDF()

STATIC FNS:	none

DESCRIPTION:	

REFERENCES:	none

REFERENCED BY:	main()

COPYRIGHT:	University Corporation for Atmospheric Research, 1996-7
-------------------------------------------------------------------------
*/

#include "define.h"
#include <raf/constants.h>
#include <raf/vardb.h>

extern int dataRate;

/* -------------------------------------------------------------------- */
void CreatePlainNetCDF(FILE *fp)
{
  int	ndims, dims[3], TimeDim, RateDim;
  char	*p;
  float	missing_val = MISSING_VALUE;
  bool	varDB = TRUE;

  if (InitializeVarDB("VarDB") == ERR)
    if (InitializeVarDB("/home/local/proj/defaults/VarDB") == ERR)
      {
      fprintf(stderr,"Can't open ./VarDB or /home/local/proj/defaults/VarDB\n");
      varDB = FALSE;
      }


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


  /* Time segments.  Will be updated later.
   */
  nc_put_att_text(ncid, NC_GLOBAL, "TimeInterval", DEFAULT_TI_LENGTH, buffer);


  /* First dimension is time dimension.
   * Second is Rate in Hz.
   * Third is Vector Length.
   */
  ndims = 1;
  dims[0] = TimeDim;

  /* Plain files have no date.  Time units are midnight of the -d or -b
   * date, or 1970-01-01 without either, as in asc2cdf.
   */
  if (strlen(FlightDate) > 0)
    nc_put_att_text(ncid, NC_GLOBAL, "FlightDate", strlen(FlightDate)+1, FlightDate);

  if (!flightDateGiven)
    {
    memset(&StartFlight, 0, sizeof(StartFlight));
    StartFlight.tm_year = 70;
    StartFlight.tm_mday = 1;
    }

  createTime(dims);



  /* For each variable:
   *	- Set dimensions
   *	- define variable
   *	- Set attributes
   *	- Set data_pointer
   */
  while (strlen(fgets(buffer, BUFFSIZE, fp)) < 2)
    ;

  if (isdigit(buffer[0]))
    {
    fprintf(stderr, "plain.c: no variable names, fatal.\n");
    exit(1);
    }

  /* Attempt to skip title for 'time' column.
   */
  if ((p = strtok(buffer, " \t\n")) == buffer)
    p = strtok(NULL, " \t\n");

  nVariables = 0;
  ndims = 2;
  dims[1] = RateDim;

  do
    {
    printf("Creating variable [%s]\n", p);
    printf(" nc_def_var = %d\n",
	nc_def_var(ncid, p, NC_FLOAT, ndims, dims, &varid[nVariables]));

    nc_put_att_float(ncid,varid[nVariables],"_FillValue",NC_FLOAT,1,&missing_val); 
    const char * s1 =
#ifdef VARDB
        varDB ? VarDB_GetUnits(p) :
#endif
        noUnits;
    nc_put_att_text(ncid, varid[nVariables], "units", strlen(s1)+1, s1);

    s1 =
#ifdef VARDB
        varDB ? VarDB_GetTitle(p) :
#endif
        noTitle;
    nc_put_att_text(ncid, varid[nVariables], "long_name", strlen(s1)+1, s1);

    ++nVariables;
    }
  while ((p = strtok(NULL, " \t\r\n")) );

  nc_enddef(ncid);

  if (varDB)
    ReleaseVarDB();

}	/* END CREATEPLAINNETCDF */

/* END PLAIN.C */
