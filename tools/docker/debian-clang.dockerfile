
ARG IMAGE=debian:testing

FROM ${IMAGE}

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y \
    r-base cmake libcurl4-openssl-dev libssl-dev clang-19

# Not all versions of ubuntu/debian have libabsl-dev
RUN apt-get install -y libabsl-dev || true

# Make sure we can use all cores to install things
RUN mkdir ~/.R && echo "MAKEFLAGS = -j$(nproc)" > ~/.R/Makevars

# Use Clang for the R package and its CMake dependencies.
RUN echo "CC=clang-19" >> ~/.R/Makevars
RUN echo "CXX=clang++-19" >> ~/.R/Makevars
RUN echo "CXX20=clang++-19" >> ~/.R/Makevars

RUN R -e 'install.packages(c("wk", "bit64", "Rcpp", "testthat"), repos = "https://cloud.r-project.org")'

CMD R CMD INSTALL /s2 --preclean && R -e 'testthat::test_local("/s2")'

