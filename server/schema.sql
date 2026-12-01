CREATE TABLE <TABLENAME> (
    timestamp  TIMESTAMPTZ NOT NULL,
    latitude   DOUBLE PRECISION NOT NULL,
    longitude  DOUBLE PRECISION NOT NULL,
    altitude   DOUBLE PRECISION,
    speed      DOUBLE PRECISION,
    satellites INTEGER
);
